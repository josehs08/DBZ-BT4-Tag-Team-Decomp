#ifndef BT4_VERSION_H
#define BT4_VERSION_H
/* Upstream engine versions and BT4 revisions are independent release axes.
   This fork's releases: the upstream 0.1.40.0 base (R4 6.0) plus this fork's own revision. */
#define BT4_UPSTREAM_VERSION "0.1.39.5"
#define BT4_PROJECT_VERSION "0.1.40.0"
#define BT4_REVISION 7
#define BT4_REVISION_PATCH 0
#define BT4_DISPLAY_VERSION "R7"
#if defined(BT4_TAG_TEAM_PREVIEW)
#undef BT4_DISPLAY_VERSION
#define BT4_DISPLAY_VERSION "R7 Test"
#elif defined(BT4_DEVELOPMENT_BUILD)
#undef BT4_DISPLAY_VERSION
#define BT4_DISPLAY_VERSION "R7 Dev"
#endif
#define BT4_RELEASE_TITLE "R7"
#define BT4_CANONICAL_VERSION "0.1.40.0-R7"
#define BT4_LEGACY_BRIDGE_VERSION "0.1.39.5"
#define BT4_SETTINGS_REDESIGN 1
/* This fork plays online only among friends, through its own room service (port/matchmaking): no accounts, Ranked,
   public queues, Dios Tube or other features of the upstream servers. */
#define BT4_PRIVATE_ONLINE 1
#endif
