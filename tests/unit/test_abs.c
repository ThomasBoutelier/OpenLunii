/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_test.h"
#include "net/ol_abs.h"
#include "fake_net.h"

static ol_abs_t ol_client;
static ol_fake_net_t ol_server;
static void ol_setup(void)
{
    ol_net_port_t net = ol_fake_net_init(&ol_server);
    OL_CHECK_EQ_INT(ol_abs_init(&ol_client,net,"https://abs","test"),OL_ERR_ARG);
    OL_CHECK_EQ_INT(ol_abs_init(&ol_client,net,"http://abs/","test"),OL_OK);
    OL_CHECK_EQ_INT(net.wifi_status(net.ctx),OL_WIFI_DOWN);
    OL_CHECK_EQ_INT(net.wifi_connect(net.ctx,"ssid","psk"),OL_OK);
    OL_CHECK_EQ_INT(net.wifi_status(net.ctx),OL_WIFI_CONNECTING);
    net.poll(net.ctx);
    OL_CHECK_EQ_INT(net.wifi_status(net.ctx),OL_WIFI_UP);
    ol_server.chunk = 1;
}
static ol_status_t ol_wait(ol_status_t started)
{
    if (started!=OL_OK) return started;
    for (unsigned i=0; ol_client.busy && i<10000; ++i) ol_client.net.poll(ol_client.net.ctx);
    OL_CHECK(!ol_client.busy);
    return ol_client.status;
}
OL_TEST(ol_catalogue)
{
    ol_setup();
    ol_abs_result_t *r = &ol_client.result;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_libraries(&ol_client)),OL_OK);
    OL_CHECK_EQ_STR(r->rows[0].title,"Library");
    for (unsigned page=0;page<3;++page) {
        OL_CHECK_EQ_INT(ol_wait(ol_abs_items(&ol_client,"lib",1,page)),OL_OK);
        OL_CHECK_EQ_INT(r->count,page<2);
        if (page<2) OL_CHECK_EQ_STR(r->rows[0].id,page ? "p" : "b");
    }
    OL_CHECK_EQ_INT(ol_wait(ol_abs_detail(&ol_client,"b")),OL_OK);
    OL_CHECK_EQ_INT(r->playable_count,1);
    OL_CHECK_EQ_INT(r->playables[0].segment_count,2);
    OL_CHECK_EQ_INT(r->playables[0].duration_ms,4000);
    OL_CHECK_EQ_STR(r->rows[0].author,"Ada");
    OL_CHECK_EQ_STR(r->cover,"/api/items/b/cover");
    OL_CHECK_EQ_INT(r->chapter_count,1);
    OL_CHECK_EQ_INT(r->chapters[0].start_ms,1500);
    OL_CHECK_EQ_STR(r->files[0].filename,"one.mp3");
    OL_CHECK_EQ_INT(ol_wait(ol_abs_detail(&ol_client,"p")),OL_OK);
    OL_CHECK_EQ_INT(r->rows[0].kind,OL_ABS_PODCAST);
    OL_CHECK_EQ_INT(r->playable_count,1);
    OL_CHECK_EQ_STR(r->playables[0].id,"e");
    OL_CHECK_EQ_INT(r->playables[0].duration_ms,5125);
    OL_CHECK_EQ_INT(r->playables[0].published_at,1700000000);
    OL_CHECK_EQ_STR(r->files[r->playables[0].first_segment].ino,"3");
}
OL_TEST(ol_json_limits)
{
    ol_setup();
    char json[1800], description[1200];
    memset(description,'a',sizeof description-1);
    description[sizeof description-1]=0;
    snprintf(json,sizeof json,"{\"libraries\":[{\"id\":\"a\",\"extra\":[{\"description\":\"%s\"}],"
             "\"name\":\"caf\\u00e9\"},{\"id\":\"b\"}]}",description);
    ol_server.json_override=json;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_libraries(&ol_client)),OL_OK);
    OL_CHECK_EQ_STR(ol_client.result.rows[0].title,"café");
    OL_CHECK_EQ_STR(ol_client.result.rows[1].title,"");
    snprintf(json,sizeof json,"{\"libraries\":[{\"id\":\"%s\"}]}",description);
    OL_CHECK_EQ_INT(ol_wait(ol_abs_libraries(&ol_client)),OL_ERR_FULL);
    description[65]=0;
    snprintf(json,sizeof json,"{\"libraries\":[{\"id\":\"%s\"}]}",description);
    OL_CHECK_EQ_INT(ol_wait(ol_abs_libraries(&ol_client)),OL_ERR_FULL);
    const char *bad[] = {"{}", "{\"libraries\":[{}]}", "{\"libraries\":[",
        "{\"libraries\":[],}", "{\"libraries\":[],\"x\":nope}"};
    for (size_t i=0;i<OL_ARRAY_SIZE(bad);++i) {
        ol_server.json_override=bad[i];
        OL_CHECK_EQ_INT(ol_wait(ol_abs_libraries(&ol_client)),OL_ERR_FORMAT);
        OL_CHECK_EQ_INT(ol_client.result.count,0);
    }
}
OL_TEST(ol_merge)
{
    const struct { unsigned lt, rt, lp, rp, pos; bool lf, rf, finished; } cases[] = {
        {5,1,2,9,2,false,false,false},{1,5,9,2,2,true,false,true},
        {0,0,9,2,9,false,true,true},{5,5,2,9,9,false,false,false},
        {5,5,2,2,2,true,false,true}
    };
    for (size_t i=0;i<OL_ARRAY_SIZE(cases);++i) {
        ol_abs_progress_t l={.last_update_ms=cases[i].lt,.current_ms=cases[i].lp,.finished=cases[i].lf};
        ol_abs_progress_t r={.last_update_ms=cases[i].rt,.current_ms=cases[i].rp,.finished=cases[i].rf};
        ol_abs_progress_t winner=ol_abs_merge_progress(l,r);
        OL_CHECK_EQ_INT(winner.current_ms,cases[i].pos);
        OL_CHECK_EQ_INT(winner.finished,cases[i].finished);
    }
}
typedef struct { uint8_t bytes[2][2048]; size_t size[2]; bool cut; } ol_store_t;
static int ol_read(void *ctx,unsigned slot,void *buf,size_t cap,size_t *n)
{
    ol_store_t *s=ctx;
    *n=s->size[slot];
    if (!*n) return OL_ERR_NOT_FOUND;
    if (*n>cap) return OL_ERR_FULL;
    memcpy(buf,s->bytes[slot],*n);
    return OL_OK;
}
static int ol_write(void *ctx,unsigned slot,const void *buf,size_t n)
{
    ol_store_t *s=ctx;
    if (n>sizeof s->bytes[0]) return OL_ERR_FULL;
    size_t write_len=s->cut ? n/2 : n;
    memcpy(s->bytes[slot],buf,write_len);
    if (s->size[slot]<write_len) s->size[slot]=write_len;
    return s->cut ? OL_ERR_IO : OL_OK;
}
OL_TEST(ol_sync)
{
    ol_setup();
    ol_store_t store={0};
    ol_slot_store_t port={&store,ol_read,ol_write};
    ol_abs_queue_t q;
    ol_abs_progress_t p={.current_ms=1234,.duration_ms=5125,.progress_ppm=240780,.last_update_ms=999};
    OL_CHECK_EQ_INT(ol_abs_queue_load(&q,port),OL_OK);
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"p/e",p),OL_OK);
    OL_CHECK_EQ_INT(q.clock_ms,1000);
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"b",p),OL_OK);
    store.cut=true;
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"p/e",p),OL_ERR_IO);
    OL_CHECK_EQ_INT(q.clock_ms,1001);
    OL_CHECK_EQ_INT(ol_abs_queue_load(&q,port),OL_OK);
    OL_CHECK_EQ_INT(q.count,2);
    OL_CHECK_EQ_INT(q.entries[0].value.last_update_ms,1000);
    store.cut=false;
    ol_server.fault=OL_FAKE_500;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_replay(&ol_client,&q)),OL_ERR_IO);
    OL_CHECK_EQ_INT(q.count,2);
    ol_server.fault=OL_FAKE_OK;
    OL_CHECK_EQ_INT(ol_abs_replay(&ol_client,&q),OL_OK);
    p.finished=true;
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"p/e",p),OL_OK);
    OL_CHECK_EQ_INT(ol_wait(OL_OK),OL_OK);
    OL_CHECK_EQ_INT(q.count,2);
    store.cut=true;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_replay(&ol_client,&q)),OL_ERR_IO);
    OL_CHECK_EQ_INT(q.count,2);
    store.cut=false;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_replay(&ol_client,&q)),OL_OK);
    OL_CHECK_EQ_INT(ol_abs_queue_load(&q,port),OL_OK);
    OL_CHECK_EQ_INT(q.count,1);
    OL_CHECK_EQ_STR(q.entries[0].id,"b");
    OL_CHECK_EQ_INT(ol_wait(ol_abs_replay(&ol_client,&q)),OL_OK);
    OL_CHECK_EQ_INT(ol_wait(ol_abs_get_progress(&ol_client,"b")),OL_OK);
    OL_CHECK(!ol_client.result.progress.finished);
    OL_CHECK_EQ_INT(ol_wait(ol_abs_get_progress(&ol_client,"p/e")),OL_OK);
    ol_abs_progress_t got=ol_client.result.progress;
    OL_CHECK_EQ_INT(got.current_ms,1234);
    OL_CHECK_EQ_INT(got.duration_ms,5125);
    OL_CHECK_EQ_INT(got.progress_ppm,240780);
    OL_CHECK_EQ_INT(got.last_update_ms,1002);
    OL_CHECK(got.finished);
}
OL_TEST(ol_queue_limits)
{
    ol_store_t store={0};
    ol_slot_store_t port={&store,ol_read,ol_write};
    ol_abs_queue_t q;
    ol_abs_progress_t p={0};
    OL_CHECK_EQ_INT(ol_abs_queue_load(&q,port),OL_OK);
    for (unsigned i=0; i<OL_ABS_MAX_PENDING; ++i) {
        char key[24];
        snprintf(key,sizeof key,"p/episode-%u",i);
        OL_CHECK_EQ_INT(ol_abs_enqueue(&q,key,p),OL_OK);
    }
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"extra",p),OL_ERR_FULL);
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"p/episode-0",p),OL_OK);
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"p/a/b",p),OL_ERR_ARG);
    p.last_update_ms = UINT64_MAX;
    OL_CHECK_EQ_INT(ol_abs_enqueue(&q,"p/episode-0",p),OL_ERR_FULL);
    OL_CHECK_EQ_INT(ol_abs_queue_load(&q,port),OL_OK);
    OL_CHECK_EQ_INT(q.count,OL_ABS_MAX_PENDING);
    OL_CHECK_EQ_INT(q.clock_ms,OL_ABS_MAX_PENDING+1);
}
typedef struct { char bytes[32]; size_t n; } ol_file_t;
static ol_status_t ol_append(void *ctx,uint64_t offset,const uint8_t *buf,size_t n)
{
    ol_file_t *f=ctx;
    if (offset!=f->n || n>=sizeof f->bytes-f->n) return OL_ERR_IO;
    memcpy(f->bytes+f->n,buf,n);
    f->n+=n;
    return OL_OK;
}
OL_TEST(ol_transfer)
{
    ol_setup();
    ol_file_t file={0};
    ol_abs_writer_t writer={&file,ol_append};
    ol_server.chunk=7;
    ol_server.fault=OL_FAKE_CUT;
    ol_server.cut_after=9;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_download(&ol_client,"b","1",0,writer)),OL_ERR_IO);
    OL_CHECK_EQ_INT(file.n,9);
    ol_server.fault=OL_FAKE_OK;
    ol_server.json_override="range ignored";
    OL_CHECK_EQ_INT(ol_wait(ol_abs_download(&ol_client,"b","1",file.n,writer)),OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(file.n,9);
    ol_server.json_override=NULL;
    OL_CHECK_EQ_INT(ol_abs_download(&ol_client,"b","1",file.n,writer),OL_OK);
    ol_client.net.poll(ol_client.net.ctx);
    /* A failed writer must propagate through poll without advancing the offset. */
    ++file.n;
    OL_CHECK_EQ_INT(ol_wait(OL_OK),OL_ERR_IO);
    --file.n;
    OL_CHECK_EQ_INT(ol_client.offset,file.n);
    OL_CHECK_EQ_INT(ol_wait(ol_abs_download(&ol_client,"b","1",file.n,writer)),OL_OK);
    OL_CHECK_EQ_STR(file.bytes,"simulated audio bytes");
    ol_server.fault=OL_FAKE_401;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_libraries(&ol_client)),OL_ERR_IO);
    OL_CHECK_EQ_INT(ol_client.http_status,401);
    ol_server.fault=OL_FAKE_TIMEOUT;
    OL_CHECK_EQ_INT(ol_wait(ol_abs_libraries(&ol_client)),OL_ERR_IO);
    ol_server.fault=OL_FAKE_OK;
    OL_CHECK_EQ_INT(ol_abs_libraries(&ol_client),OL_OK);
    OL_CHECK_EQ_INT(ol_abs_detail(&ol_client,"b"),OL_ERR_STATE);
    ol_client.net.http_abort(ol_client.net.ctx,ol_client.handle);
    OL_CHECK_EQ_INT(ol_wait(OL_OK),OL_ERR_IO);
}
int main(void) { return OL_RUN(ol_catalogue,ol_json_limits,ol_merge,ol_sync,ol_queue_limits,ol_transfer); }
