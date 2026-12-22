#ifndef RUNTIME_H
#include <string>
#include <pthread.h>
#include <netparms.h>
#include <set>
#include <optional>
#include <chain.h>
#include <block.h>
#include <blockpool.h>
#include <bqueue.h>
#include <ezexcept.h>

// VDIF header user data codes
#define DROPPED_FRAME 56
#define DROPPED_STREAM 89
#define STREAM_RESTART 34

typedef std::set<pthread_t> threadset_type;

class runtime {
public:
    // these were in netparms_type
    unsigned int port;    // network port
    unsigned int nblock;    // The workbuf in uspsreader has this many blocks.
    int ackPeriod;

    chain                  processingchain;

    std::string host;   // for ACK

    // stats and transfermode are kept in to reduce changes to other code that uses them (interchains).
    // Probably can be removed otherwise.
    //chainstats_type        statistics;

    // The global transfermode and submode/status
    //transfer_type          transfermode;
    //transfer_submode       transfersubmode;


    // shared access between multiple threads.
    // please grab/release lock. Use the scoped lock to make it automatic.
    void lock( void );
    void unlock( void );

    // The mutex for locking
    pthread_mutex_t               rte_mutex;

    // the queue that can be used to communicate data between runtimes
    bqueue<block>*         interchain_source_queue;

    // these were in fdreaderargs
    int    fd;         
    pthread_t*      threadid;         // pthreads not VDIF threads
    threadset_type  threads;
    bool finished;
    blockpool_type *pool;
    uint64_t max_bytes_to_cache;
    
    bool check_vdif_spec();


    // The policy is that the stuff relating to VDIF configuration MUST be set explicitly.


    // setters and checkers
    void set_framesize(const unsigned fs);
    void set_blocksize(const unsigned bs);
    void set_nchannel(const unsigned nc);
    void set_bits_per_sample(const unsigned bps);


    // getters. These will fail if they are not set.
    unsigned const get_framesize();
    unsigned const get_blocksize();
    unsigned const get_nchannel();
    unsigned const get_bits_per_sample();


    runtime();

private:
    // These are NOT optional

    // were in runtime sizes
    std::optional<unsigned> framesize;     // VDIF frame size (not including a sequence number)
    // blocksize is assumed to be 16 in various places in the code. FIX
    std::optional<unsigned> blocksize;     // multiple of read_size eg. 16 x read_size

    std::optional<unsigned> nchannel;          // must be power of 2
    std::optional<unsigned> bits_per_sample;


};

struct scopedrtelock {
    public:
        scopedrtelock(runtime& rte);
        ~scopedrtelock();
    private:
        // nice. a reference as datamember. since the lifetime of this
        // object is small and its undefaultcreatable/copyable/assignable
        // that's ... doable.
        runtime&   rteref;

        // no default c'tor
        scopedrtelock();
        // nor copy
        scopedrtelock(const scopedrtelock&);
        // nor assignment
        const scopedrtelock& operator=(const scopedrtelock&);
};

// statements 'e' will only be evaluated if an exception is thrown!
// they do NOT behave like a 'finally'
#define RTE3EXEC(r, f, e) \
    try { \
        scopedrtelock  sC0p3dL0KkshZh(r); \
        f;\
    }\
    catch (...) { \
        e;\
        throw; \
    }

#define RTEEXEC(r, f) \
    RTE3EXEC(r, f, ;)

#define RUNTIME_H
#endif

