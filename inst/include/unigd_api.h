#ifndef UNIGD_EXTERNAL_API_H
#define UNIGD_EXTERNAL_API_H

#ifndef R_NO_REMAP
#define R_NO_REMAP
#endif

#include <Rinternals.h>
#include <R_ext/Rdynload.h>

#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include <unigd_api_v1.h>

static inline int unigd_api_v1_create(unigd_api_v1 **api)
{
    static int(*ptr_api_v1_create)(unigd_api_v1 **) = NULL;
    if (ptr_api_v1_create == NULL) {
        ptr_api_v1_create = (int(*)(unigd_api_v1 **)) R_GetCCallable("unigd", "api_v1_create");
    }
    return ptr_api_v1_create(api);
}

static inline int unigd_api_v1_destroy(unigd_api_v1 *api)
{
    static int(*ptr_api_v1_destroy)(unigd_api_v1 *) = NULL;
    if (ptr_api_v1_destroy == NULL) {
        ptr_api_v1_destroy = (int(*)(unigd_api_v1 *)) R_GetCCallable("unigd", "api_v1_destroy");
    }
    return ptr_api_v1_destroy(api);
}

// Revision of the API struct of the installed unigd: which appended members
// it has (see unigd_api_v1.h). Read from info(), which every unigd has, so it
// is safe with any unigd version. Revision 1: unigd >= 0.2.0.9002. Revision
// 2: unigd >= 0.2.0.9005.
// Contract: every unigd that reports a version at or above the first version
// of a revision has its members (no release above that version without them,
// including backports); later revisions name their first version here.
static inline int unigd_api_v1_revision(unigd_api_v1 *api)
{
    static const long first[2][4] = {{0, 2, 0, 9002}, {0, 2, 0, 9005}};
    long v[4] = {0, 0, 0, 0};
    const char *s = api ? api->info() : NULL;
    if (s == NULL || strncmp(s, "unigd ", 6) != 0) {
        return 0;
    }
    s += 6;
    for (int i = 0; i < 4; ++i) {
        char *end;
        v[i] = strtol(s, &end, 10);
        if (end == s || *end != '.') {
            break;
        }
        s = end + 1;
    }
    int rev = 0;
    for (int r = 0; r < 2; ++r) {
        int cmp = 0;
        for (int i = 0; i < 4 && cmp == 0; ++i) {
            cmp = (v[i] > first[r][i]) - (v[i] < first[r][i]);
        }
        if (cmp < 0) {
            break;
        }
        rev = r + 1;
    }
    return rev;
}

#endif // UNIGD_EXTERNAL_API_H
