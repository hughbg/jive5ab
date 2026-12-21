// reading UDP-with-sequence number (fill in missing pkts)
// Copyright (C) 2007-2023 Marjolein Verkouter
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// any later version.
// 
// This program is distributed in the hope that it will be useful, but WITHOUT ANY
// WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
// PARTICULAR PURPOSE.  See the GNU General Public License for more details.
// 
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
// 
// Author:  Marjolein Verkouter - verkouter@jive.eu
//          Joint Institute for VLBI in Europe
//          P.O. Box 2
//          7990 AA Dwingeloo
#ifndef JIVE5A_THREADFNS_UDPSREADER_H
#define JIVE5A_THREADFNS_UDPSREADER_H


#include <runtime.h>
#include <evlbidebug.h>
#include <dosyscall.h>
#include <threadfns/do_push_block.h>

template <typename Item>
struct th_type {
    typedef outq_type<Item> th_outq_type;
    runtime*      network;
    outq_type<Item>*   outq;

    th_type(runtime* fdr, outq_type<Item>* oq):
        network( fdr ), outq( oq )
    {}
};

// Non-templated udps reader functions
// only the high-level udpsreader will be templated to output
// blocks or tagged blocks - the lowest level readers just
// deliver blocks
void udpsreader_bh(outq_type<block>* outq, sync_type< sync_type<runtime> >* argsargs);
//void udpsreader_th_nonzeroeing(inq_type<block>* inq, outq_type<block>* outq, sync_type<runtime*>* args);

// In this top half there will be no zeroes; read_size == write_size
struct vdif_header {
    // Word 0
    uint32_t      epoch_seconds:30;
    uint8_t       legacy:1, invalid:1;
    // Word 1
    uint32_t      data_frame_num:24;
    uint8_t       ref_epoch:6, unused:2;
    // Word 2
    uint32_t      data_frame_len8:24;
    uint8_t       log2nchans:5, version:3;
    // Word 3
    uint16_t      station_id:16, thread_id:10;
    uint8_t       bits_per_sample:5, complex:1;
    // Word 4
    uint32_t      user_data1:24;
    uint8_t       edv:8;

    vdif_header() {
        ::memset((void*)this, 0x0, sizeof(vdif_header));
        this->legacy = 1;
    }
#if 0
    // Word 4
    uint32_t      user_data1:24;
    uint8_t       edv:8;
  // Word 5-7
  uint32_t      user_data2,user_data3,user_data4;
#endif
};


template <typename THType>
void udpsreader_th_nonzeroeing(inq_type<block>* inq, sync_type<THType>* st_th) {
    runtime                      *rteptr = st_th->userdata->network;
    typename THType::th_outq_type* outq  = st_th->userdata->outq;

    const unsigned int wr_size   = rteptr->get_framesize();
    const unsigned int blocksize = rteptr->get_blocksize();

    // Cache ANYTHING that is known & constant.
    // If a value MUST be constant, then MAKE IT SO.
    const unsigned int n_dg_p_block   = blocksize/wr_size;

    //   * one prototype block with fillpattern + zeroes etc
    //     in the right places to initialize a freshly allocated
    //     block with
    block                   b;
    unsigned char*          fpblock = new unsigned char[ wr_size ];
    unsigned char*          flagptr;
    unsigned char*          dataptr;
    
    // Fill the fillpattern block with fillpattern
    {
        uint64_t*      dgptr   = (uint64_t*)fpblock;
        const uint64_t fillpat = ((uint64_t)0x11223344 << 32) + 0x11223344;

        for(unsigned int i=wr_size, j=0; i>=sizeof(uint64_t); i-=sizeof(uint64_t), j++)
            dgptr[j] = fillpat;

        // If we're recording VDIF, we overwrite the first 16 bytes
        // with a valid 'invalid' VDIF header. Only the frame size
        // and valid flag will contain useful information
        if( true ) {                   // is_vdif(rteptr->trackformat()) ) {
            vdif_header*  vdifh = (vdif_header*)fpblock;

            ::memset(fpblock, 0x0, sizeof(vdif_header));
            vdifh->invalid         = 1;
            vdifh->data_frame_len8 = (wr_size / 8);
            vdifh->user_data1 = DROPPED_FRAME;

            DEBUG(-1, "udpsreader_th_nonzeroeing: detected VTP, 'invalid' marked VDIF frame replaces missing data" << std::endl);
        }
    }

    // Ok, fall into our main loop
    DEBUG(0, "udpsreader_th_nonzeroeing/starting " << std::endl);
    while( inq->pop(b) ) {
        dataptr = (unsigned char*)b.iov_base;
        flagptr = dataptr + blocksize;

        for(unsigned int i=0; i<n_dg_p_block; i++, dataptr+=wr_size)
            if( flagptr[i]==0 )
                ::memcpy(dataptr, fpblock, wr_size);
            else if( flagptr[i]==2 ) {
                // This is a stream separator block. Indicate STREAM_RESTART in the first block
                // and leave the rest as DROPPED_FRAMES.
                ::memcpy(dataptr, fpblock, wr_size);
                if ( i == 0 ) {
                    vdif_header*  vdifh = (vdif_header*)dataptr;
                    vdifh->user_data1 = STREAM_RESTART;
                }
            }
        if( outq->push(b.sub(0, std::min(blocksize, (unsigned int)b.iov_len)))==false )
            break;

        b = block();
    }
    DEBUG(0, "udpsreader_th_nonzeroeing/done " << std::endl);
    delete [] fpblock;
    
}


// The actual udpsreader does nothing but build up a local processing chain
template <typename Item>
void udpsreader(outq_type<Item>* outq, sync_type<runtime>* args) {
    // netreader is part of a chain, and is a producer, as it only has an output queue.
    // netreader calls this function and hands netreader's output queue to this function.
    // This function creates a local chain which will have totally separate queues.
    // However, finally the output of this local chain has to be put into "outq".
    // That is done by block tagger.


    // Here we do the pre-check that everything points at something
    chain         c;
    runtime *rteptr = args->userdata;
    
    ASSERT_COND( rteptr  );

    // Before diving in too deep  ...
    // this asserts that all sizes make sense and meet certain constraints
    RTEEXEC(*rteptr, rteptr->check_vdif_spec());


    // Build local processing chain
    // If we're actually reading UDPS-with-no-reordering we only need
    // to change the bottom half - the bit that does the physical readin' :-)
    c.add(&udpsreader_bh, 2, args);                 // is a producer - only has output queue
    //c.add(&udpsreader_th_nonzeroeing, 2, rteptr);   // is a producer/consumer, has input and output queue
    c.add(&udpsreader_th_nonzeroeing< th_type<Item> >, th_type<Item>(args->userdata, outq));

    DEBUG(0, "udpsreader/manager starting" << std::endl<<std::flush);
    c.run();
        DEBUG(0, "udpsreader/after run" << std::endl<<std::flush);
    // and wait until it's done ...
    c.wait();
    // Now grab a lock on the sync type and inform them we've really
    // finished. There may be a cancel function waiting for this condition
    // to happen
    args->lock();
    rteptr->finished = true;
    args->cond_broadcast();
    args->unlock();
    DEBUG(2, "udpsreader/manager done" << std::endl);
}

#endif
