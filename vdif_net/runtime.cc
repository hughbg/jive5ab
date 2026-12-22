
#include <runtime.h>


DECLARE_EZEXCEPT(runtime_error)
DEFINE_EZEXCEPT(runtime_error)


runtime::runtime():
    nblock(0), port(0), host(""), threadid(NULL), fd(-1),
    finished( false ), pool( NULL), ackPeriod(10), max_bytes_to_cache(256*1024*1024)
{
    PTHREAD_CALL( ::pthread_mutex_init(&rte_mutex, 0) );

}

bool runtime::check_vdif_spec() {
    get_framesize();
    get_blocksize();
    get_nchannel();
    get_bits_per_sample();
    
    return true;
}

// setters and checkers

void runtime::set_framesize(const unsigned fs) {
    EZASSERT(fs>0 && fs%8==0, runtime_error);
    framesize = fs;
}

void runtime::set_blocksize(const unsigned bs) {
    EZASSERT(framesize, runtime_error);
    EZASSERT(bs>0 && bs%(*framesize)==0, runtime_error);
    blocksize = bs;
}

void runtime::set_nchannel(const unsigned nc) {
    EZASSERT(nc>0 && (nc & (nc - 1)) == 0, runtime_error);
    nchannel = nc;
}

void runtime::set_bits_per_sample(const unsigned bps) {
    EZASSERT(bps>0 && bps<=32, runtime_error);
    bits_per_sample = bps;
}


// getters
unsigned const runtime::get_framesize() {
    EZASSERT(framesize, runtime_error);
    return *framesize;
}


unsigned const runtime::get_blocksize() {
    EZASSERT(blocksize, runtime_error);
    return *blocksize;
}

unsigned const runtime::get_nchannel() {
    EZASSERT(nchannel, runtime_error);
    return *nchannel;
}

unsigned const runtime::get_bits_per_sample() {
    EZASSERT(bits_per_sample, runtime_error);
    return *bits_per_sample;
}


// scoped lock for the runtime
scopedrtelock::scopedrtelock(runtime& rte):
    rteref(rte)
{
  rteref.lock();
}

scopedrtelock::~scopedrtelock() {
    rteref.unlock();
}

void runtime::lock( void ) {
    PTHREAD_CALL( ::pthread_mutex_lock(&rte_mutex) );
}
void runtime::unlock( void ) {
    PTHREAD_CALL( ::pthread_mutex_unlock(&rte_mutex) );
}
