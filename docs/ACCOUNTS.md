# Profiles and achievements

[Back to README](../README.md) · [Research: #16](https://github.com/motherbyte/dreamports/issues/16) · [Built in: #68](https://github.com/motherbyte/dreamports/issues/68)

## In plain words

Players can make a **profile** on dreamports.net to keep the achievements they earn in Sonic Advance Dreamport, on any device. They sign in with an account they already have: **Google, Discord, Steam or GitHub**. The first time, they pick a player name and the profile is made. The site keeps only the id each service gives the account, never its email address, password, name or friends, and has no password of its own. A profile can link more than one of those accounts, so any of them signs in to it. A profile is private until its player makes it public.

The games played on dreamports.net load a small script, `/dreamports.js`. When a player earns an achievement, the game calls `dreamports.unlock(id)`, and the script saves it to the profile of whoever is signed in. With nobody signed in, it does nothing: the game keeps the achievement on the device, and the profile claims it when its player signs in. While signed in, the game also shows the achievements its player earned on other devices. A Dreamport's page on the site shows how many are earned and a row of its trophies, and its Achievements page lists every one with the day it was earned, each earned one's trophy gold, from the device and, while signed in, from the profile.

## Where it runs

Everything is on Cloudflare's free plan (#16):

- The site's pages are plain files, as before, and so are the games in [`games/`](../games/README.md). A small Worker, [`worker/index.ts`](../worker/index.ts), answers only `/api/` and `/players/<name>/` ([`wrangler.jsonc`](../wrangler.jsonc)).
- Profiles live in a D1 database, `dreamports-accounts`. Pull request previews use their own, `dreamports-accounts-previews`, so trying a preview never touches real profiles. The Worker makes its tables itself the first time it uses a database.
- Signing in is [`worker/ways.ts`](../worker/ways.ts): OAuth 2.0 with PKCE for Google, Discord and GitHub, and OpenID 2.0 for Steam, with the Worker's own `fetch` and Web Crypto and no library. Each service's sign-in is free.
- On a computer, `npm run worker` builds the site and runs it at `http://localhost:8787` with the Worker and a local database. Steam signs in there as it is. Google, Discord and GitHub need their apps' secrets in a `.dev.vars` file next to `wrangler.jsonc` (`GOOGLE_CLIENT_SECRET=…`, one per line), which git ignores and which must never be committed.

The games under `/play/` never run the Worker: the free plan serves plain files without limit but runs the Worker at most 100,000 times a day, and Sonic Advance Dreamport alone loads over 200 files each time it starts. Every copy of the site, such as a preview or `npm run worker`, plays the games in its own `games/` folder, with its own profiles.

## The sign-in apps

Google, Discord and GitHub each know the site as an app, which has an id and a secret. The ids aren't secret: they're in [`wrangler.jsonc`](../wrangler.jsonc) under `vars`, and again under `previews.vars`. The secrets are kept by Cloudflare as the Worker's secrets `GOOGLE_CLIENT_SECRET`, `DISCORD_CLIENT_SECRET` and `GITHUB_CLIENT_SECRET`. Without its secret, a service's button says the sign-in didn't work.

| Service | The app | It asks for |
| :--- | :--- | :--- |
| Google | An OAuth client (Web application) in the Google Cloud project "Dreamports", with the Google Auth Platform's branding set to Dreamports, in production | `openid` only: the account's id, with no email or name |
| Discord | The application "Dreamports" in the Discord Developer Portal, under OAuth2 | `identify` only, without `email` |
| GitHub | The GitHub App "Dreamports" on the owner's account, with no permissions and no webhook | Nothing beyond the public profile, of which the site keeps only the id |
| Steam | None: Steam's OpenID sign-in needs no app or key | The account's Steam id |

Each app sends players back only to the addresses it lists, `<site>/api/oauth/<service>/callback`, where `<service>` is `google`, `discord` or `github`, for these sites:

- `https://dreamports.net`
- `http://localhost:8787`, for `npm run worker`
- while previews are on (they're off since #1659), each pull request preview that should sign in, such as `https://<branch>-dreamports.<account>.workers.dev`. A new branch's preview needs its address added to the three apps; until then, its Google, Discord and GitHub buttons stop on the service's own page with an error. Steam works on any copy.

To set or change a secret: `npx wrangler secret put <NAME>` for dreamports.net, `npx wrangler preview base-config secret put <NAME>` for previews made from then on, and `npx wrangler preview secret put <NAME> --name <preview>` for a preview that already exists. Each one asks for the value; never paste a secret anywhere else.

## How a sign-in goes

1. The button opens `/api/oauth/<service>/start`. The Worker notes, in a cookie that lasts ten minutes, which service it is, a random `state` and a PKCE verifier, then sends the player to the service's own page.
2. The player signs in there and says yes. The service sends them back to `/api/oauth/<service>/callback` with a code. The Worker checks the `state`, trades the code (with the verifier and the app's secret) for the account's id, and forgets the rest. For Steam, Steam itself confirms the answer it signed.
3. If that account already signs in to a profile, the player is signed in. If not, the Worker notes the account for half an hour and the profile asks for a name; picking one makes the profile, and **Cancel** forgets the account.
4. The Worker sends the player back to `/profile/`, which hands them on to `/account/`, with how it went: `?signed-in`, `?new`, `?linked`, or `?trouble=` `cancelled`, `taken`, `expired` or `failed`, each with `&way=<service>`. The profile reads it once and puts the address back to plain `/account/`.

`/account/` is the page of the site where a player signs in and looks after their profile. `/profile/` is the launcher's own Profile screen, which is signed in from there as an app is, with a code, and keeps its token in the browser's own storage for the site (`launcher/web/store.js`).

A signed-in player can link another account from **Signs in with** on their profile (`/api/oauth/<service>/start?link`). An account that already signs in to another profile can't be linked, and a profile's last way in can't be unlinked. Unlinking an account also signs the profile out on every other device and takes away every app sign-in, so whoever signed in through it is out too.

## What a profile keeps

| What | Why | Who sees it |
| :--- | :--- | :--- |
| The name the player picks: 3 to 20 letters, numbers, `-` or `_` | To tell profiles apart; two names that differ only in capitals are the same name | The player; everyone, once the profile is public |
| A random id | To link the rest together | Nobody: it's never shown |
| For each account it signs in with: the service, the id the service gives the account, when it was linked and last used | To sign in | Nobody but the player, in their data download |
| Each achievement, by game and id, with when it was earned | The point of the profile | The player; everyone, once the profile is public |
| Whether the profile is public | The player's choice; off by default | The player |
| Each session: a SHA-256 of its cookie's value, and when it started and ends | To keep the player signed in for a year, or until they sign out | Nobody but the player, in their data download |
| Each signed-in app (`app_tokens`): an id, a SHA-256 of its `dpa_` token, its label, when it signed in, when it was last used, and when it ends | To let the launcher read and save achievements without seeing the rest of the profile, and to stand in for Turnstile's check when the player sends a report from it ([`REPORTS.md`](REPORTS.md#from-the-launcher)); can be taken away from `/account/` | The player sees labels and dates in `/account/` and their data download; tokens are never kept or shown again |
| Short-lived app sign-in grants (`app_grants`): a SHA-256 of a 60-second `127.0.0.1` PKCE code or 10-minute `XXXX-XXXX` device code | To finish signing an app in | Nobody; removed once claimed, denied, or expired |
| For half an hour after an account new to the site signs in: a SHA-256 of a cookie's value, the service and the account's id | So the player can pick a name | Nobody; it goes once the profile is made, the player cancels, or the half hour ends |

No email address, no password, no token from a service, no IP address and nothing about the device. The player can download all of it (`/api/me/data`, a JSON file) and delete all of it from the profile. Deleting also forgets the accounts it signed in with, so they're new to the site again.

The browser keeps up to three cookies, all `HttpOnly`, `Secure` and `SameSite=Lax`: `__Host-dreamports` while signed in (a year), `__Host-dreamports-oauth` while on a service's page (ten minutes), and `__Host-dreamports-new` while picking a name (half an hour). It also keeps a note, `dreamports:player` in `localStorage`, with the player's name, so `/dreamports.js` knows whether anyone is signed in without asking the site. The note also lets the launcher show the name at once on the profile, which never shows Sign in to someone signed in, and ask `/api/me` once while it rests, so the profile is ready before it opens. Nobody without a note makes that request. Beside it, `dreamports:earned` keeps what the profile had earned when the site last said, so a game's numbers and trophies are right on their first frame. Both go when the player signs out, deletes the profile or the session ends, and a failed answer changes neither. Everything on one page that wants `/api/me` shares one question.

Players must be at least 13 to make a profile, the age most game sites use for the US children's privacy law (COPPA). This is a placeholder until the owner decides in #16, and sign-up only asks the player to confirm it.

## For a game: `/dreamports.js`

A game played on dreamports.net at `/play/<game>/` uses profiles in four steps:

1. **Load the script** on the game's page:

   ```html
   <script src="/dreamports.js"></script>
   ```

2. **Unlock achievements** with `dreamports.unlock(id)`. The game comes from the page's address, so `/play/sonic-advance/` saves to `sonic-advance`. The call resolves to `true` once the achievement is saved, to `false` when nobody is signed in or it couldn't be saved, and never throws. Call it optionally, so the game works anywhere:

   ```js
   globalThis.dreamports?.unlock?.('hundred-rings');
   ```

   An id is lowercase letters, numbers and dashes, and never changes once shipped. If the same achievement comes twice, the earlier time is kept.

3. **Keep what was earned on the device** in `localStorage` as an id → time map (milliseconds since 1970). When a player signs in, the site claims that map for their profile, and `/dreamports.js` sends it again each time the game loads, in case an unlock didn't reach the site.

4. **Show what the profile earned** with `dreamports.earned()`. It resolves to the signed-in player's achievements for the game when the page loaded, from every device, as an id → time map. With nobody signed in, or the site out of reach, it resolves to `{}`; it never throws. Show those as earned, with no popup, but **keep them apart from the device's map**: if another player signs in on that device, their profile claims the device's map, and it must hold only what was earned there.

   ```js
   const fromProfile = (await globalThis.dreamports?.earned?.()) ?? {};
   ```

A game keeps achievements by having its list, `games/<game>/src/achievements/list.js`: an ES module exporting `ACHIEVEMENTS`, an array of `{ id, title, description }`. Nothing else names the game. Its page gets an Achievements section, the profile reads titles and descriptions from the list, and the Worker takes achievements only for a game whose list is on the site ([`src/lib/players.ts`](../src/lib/players.ts)).

What a device earned is kept under the `localStorage` key `<game>.achievements`, which is what the kit's `openAchievements()` uses unless it's told another. Sonic Advance Dreamport's is `onsoku.achievements`, since it came first and players have it on their devices.

## The API

All of it is under `/api/`, answers in JSON, and is never cached. Anything that changes something needs the site's own `Origin`.

| Request | What it does |
| :--- | :--- |
| `GET /api/oauth/<service>/start` | Sends the player to the service's page to sign in; with `?link`, to link that account to the signed-in profile |
| `GET /api/oauth/<service>/callback` | Where the service sends the player back: signs in, links, or asks for a name |
| `GET /api/me` | The signed-in player's profile, or `{ "player": null }`, and `pending`: the service of an account waiting for a name, or `null` |
| `PATCH /api/me` `{ public }` | Makes the profile public or private |
| `DELETE /api/me` | Deletes the profile and everything in it, and signs out |
| `GET /api/me/data` | Everything the profile keeps, as a file to download |
| `DELETE /api/me/ways/<service>` | Unlinks that account, unless it's the profile's last way in |
| `DELETE /api/me/apps/<id>` | Takes away one signed-in app token |
| `POST /api/app/loopback/approve` | Browser consent from `/account/` for an app listening on `http://127.0.0.1:<port>/callback`; issues a 60-second single-use PKCE code |
| `POST /api/app/token` | Trades a loopback `code` and PKCE `verifier` for a `dpa_` token limited to achievements (no cross-site `Origin`) |
| `POST /api/app/device/start` | Starts a browserless device sign-in and returns `device_code`, `user_code` (`XXXX-XXXX`), and `/profile/?app=code`, which hands on to `/account/` |
| `POST /api/app/device/lookup` | Browser check from `/account/` showing the waiting device's label before consent |
| `POST /api/app/device/approve` | Browser consent allowing the waiting device code |
| `POST /api/app/device/deny` | Browser action cancelling the waiting device code |
| `POST /api/app/device/poll` | Device check with `device_code` returning `pending`, `cancelled`, `expired` (`410`), or `approved` with a one-time `dpa_` token |
| `GET /api/app/achievements` | Fetches the player's name and achievements using an app `Bearer dpa_` token (optional `?game=<id>`) |
| `POST /api/app/achievements` | Saves one game (`{ game, earned }`) or many (`{ games }`) using an app `Bearer dpa_` token; earliest time wins |
| `POST /api/app/sign-out` | Takes away the calling app's `Bearer dpa_` token immediately |
| `POST /api/sign-up` `{ name, age: true }` | Makes the profile for the account waiting for a name, and signs in |
| `DELETE /api/sign-up` | Forgets the account waiting for a name |
| `POST /api/sign-out` | Signs out |
| `POST /api/achievements` `{ game, earned }` | Saves achievements, an id → time map, to the signed-in profile, and answers with `earned`: all the game's achievements on the profile |
| `GET /api/players/<name>` | A public profile: its name, when it was made and its achievements |

A sign-in on a service's page has ten minutes, and a name must be picked within half an hour. Times from a device are kept if they fall between 1 January 2026 and now; otherwise the time it arrived is kept. A profile keeps at most 500 achievements per game.

## Not done yet

- Leaderboards: phase 4 of #16.
- Limits on how fast one visitor can make profiles or send achievements.
- A game shows the profile's achievements only while it can reach the site: they aren't kept on the device for playing offline.
