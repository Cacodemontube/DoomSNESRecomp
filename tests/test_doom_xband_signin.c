/* Started by test_doom_xband_signin.py in a new, empty directory. */
#include "recomp_net/auth.h"
#include "auth/rnet_open_url.h"
#include "platform/rnet_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "sign-in line %d: %s\n", __LINE__, #x); return 1; } } while (0)

/* The test must never open the user's browser. */
static int opened;
int rnet_open_url(const char *url) {
    ++opened;
    return strcmp(url, "https://example.invalid/approve") == 0;
}

static int wait_for(int state) {
    for (int i = 0; i < 500; ++i) {
        if (rnet_account_state() == state) return 1;
        rnet_os_sleep_micros(10000);
    }
    return 0;
}

int main(int argc, char **argv) {
    char url[80];
    CHECK(argc == 3 && atoi(argv[1]) > 0 && atoi(argv[1]) <= 65535);
    CHECK(!fopen("netplay_secret", "rb"));
    const int legacy = strcmp(argv[2], "legacy") == 0;
    if (legacy) CHECK(rename("fixture.key", "netplay_secret") == 0);
    rnet_account_set_secret_path("fixture.key");
    snprintf(url, sizeof(url), "ws://127.0.0.1:%d/", atoi(argv[1]));
    CHECK(rnet_account_login_begin() != 0);
    CHECK(strstr(rnet_account_error(), "address"));
    rnet_account_init(url);

    if (legacy || strcmp(argv[2], "resume") == 0) {
        rnet_account_pump();
        CHECK(wait_for(RNET_ACCOUNT_SIGNED_IN));
        CHECK(opened == 0);
        CHECK(strcmp(rnet_account_session(), "restored") == 0);
        return 0;
    }
    /* No socket startup, LAN, WebSocket, or account pump before the click. */
    CHECK(rnet_account_login_begin() == 0);
    const int slow = strcmp(argv[2], "inflight") == 0;
    if (slow || strcmp(argv[2], "retry") == 0) {
        if (slow) {
            FILE *started = NULL;
            for (int i = 0; i < 400 && !started; ++i) {
                started = fopen("waiting", "rb");
                if (!started) rnet_os_sleep_micros(10000);
            }
            CHECK(started);
            fclose(started);
            CHECK(rnet_account_state() == RNET_ACCOUNT_WAITING);
        } else {
            CHECK(wait_for(RNET_ACCOUNT_FAILED));
            CHECK(strstr(rnet_account_error(), "502") && opened == 0);
        }
        CHECK(rnet_account_login_begin() == 0);
        if (slow) {
            FILE *resumed = fopen("resumed", "wb");
            CHECK(resumed);
            fclose(resumed);
        }
        CHECK(wait_for(RNET_ACCOUNT_SIGNED_IN));
        CHECK(opened == 1 && !rnet_account_error()[0]);
        CHECK(strcmp(rnet_account_handle(), "Tester") == 0);
        CHECK(strcmp(rnet_account_session(), "fixture-session") == 0);
        for (int i = 0; i < 10; ++i) {
            rnet_account_pump();
            CHECK(rnet_account_state() == RNET_ACCOUNT_SIGNED_IN);
            rnet_os_sleep_micros(10000);
        }
    } else {
        CHECK(wait_for(RNET_ACCOUNT_FAILED));
        CHECK(!rnet_account_session()[0]);
        CHECK(strstr(rnet_account_error(), argv[2]));
        CHECK(opened == (strcmp(argv[2], "session") == 0));
        CHECK(rnet_account_available() == (strcmp(argv[2], "does not offer") != 0));
    }
    return 0;
}
