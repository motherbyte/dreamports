# Keeping the live site up to date

[Back to README](../README.md) · [Contribution workflow](../CONTRIBUTING.md) · [The Make pages](MAKE.md) · [Built in: #277](https://github.com/motherbyte/dreamports/issues/277)

## In plain words

Everything merged into `main` is on [dreamports.net](https://dreamports.net) within a few minutes. After every merge, a workflow builds the site on GitHub's machines and puts it live on Cloudflare, which serves it. Then it compares the live site with `main`, and it does that again every few hours, in case a run was lost. If the site is behind and can't be brought up to date, it opens an issue, and closes it again once the site has caught up. So a number on a card can't quietly be out of date.

Cloudflare used to build the site itself. Its builds could fail before they started, through no fault of the code, and nothing told anyone, as with [#274](https://github.com/motherbyte/dreamports/pull/274): its numbers were right in `main`, while both of Sonic Battle Dreamport's cards kept showing the old ones. They also stopped for days whenever a month's free build minutes were used up ([#2632](https://github.com/motherbyte/dreamports/issues/2632)). GitHub's machines have no such limit in a public repository, so they do it now, and Cloudflare's own builds are off ([#2693](https://github.com/motherbyte/dreamports/issues/2693)).

## What it compares

The build writes which commit it was made from to [dreamports.net/build.json](https://dreamports.net/build.json), and the workflow, `.github/workflows/live-site.yml`, checks that it's the latest commit on `main`.

Then it reads the pages a visitor gets, and checks each Dreamport's two numbers, code ported and gameplay proven, against what its `proof/` folder makes: on its card in the Dreamports row, at `/dreamports/<id>/`, on its card in the Make row, at `/make/<game>/`, and in its place in that row, at `/make/`, which shows the numbers of the version Play opens. It looks at both what a number says and how far its bar fills, as 5.35% and 4.9% both read 5%. A game with versions in more than one language has each version's numbers checked. Both cards keep each version's numbers in a block of its own, and the check reads every block. The Make row's card shows them all, each under its language's name, so the check reads that the first is the version Play opens. The game's own card shows one version at a time, so the check reads that the only one showing at first is the version Play opens. `src/lib/cards.mjs` does this.

It also checks that no game's tasks changed since the site last read them from GitHub, which [the Make pages](MAKE.md) show. The site says when that was in [dreamports.net/make/github.json](https://dreamports.net/make/github.json), and the Make pages workflow runs whenever a task changes, so the workflow compares the two times.

The cards' check runs at the end of every build too, on `dist/`, by `src/integrations/live-site.mjs`. So a change that stops a card showing its game's numbers fails its pull request's check, and such a build never goes live.

## What it does

| When | What happens |
| :--- | :--- |
| After a merge | It builds `main` and puts it live with `npx wrangler deploy`, in about a minute. The build starts from the parts of the games' builds that the Warm CI caches workflow keeps after each merge, so it takes longer when a game's C has changed, and up to half an hour when most of a game has to be made again. |
| Right after that | It looks at the live site for up to 3 minutes. If the site is still behind, it opens an issue titled "fix: dreamports.net is behind main", assigned to the repository's owner, and the run fails. |
| Every few hours | It compares the site with `main` and with the games' tasks, and does the same if it's behind. The workflow asks for this every half hour, and GitHub starts only some of the runs that are on a clock: 14 in the three days to 21 December 2026, three to ten hours apart. |
| When a game's tasks change | [The Make pages](MAKE.md#how-it-stays-current) workflow starts it, and it does the same, as the site read the tasks before that. |
| When the bot merges [a new game's first files](TEAMS.md) | The First entry workflow starts it, as GitHub starts nothing by itself for a merge a workflow makes. |

Runs that find the issue open add nothing to it and don't fail, so there's one issue and one failure to read about, however long it lasts. The first run that finds the site up to date closes the issue with a comment.

One update runs at a time. A merge waits for the update before it to end, and the workflow then builds `main` as it is by then, so many merges close together make one or two updates, and the site keeps moving. A site built from a later commit of `main`'s than the one a run looks at counts as up to date (#1530). The Readme workflow's commits start no run, and change nothing a visitor sees, so they go live with the next merge or look.

## When its issue opens

Open the run it links to, and read the step that failed. An error in **Build main** is this repository's, and is fixed with a pull request. One in **Put it live** is Cloudflare's side or the token's: look at [Cloudflare's status page](https://www.cloudflarestatus.com/) first, and if it shows nothing and the log says the token was refused, make a new one, as below. If both steps were skipped, the repository has no token, and needs one.

The workflow tries again after the next merge, and when it next looks at the site, which can be hours later. To put `main` live at once, open the Live site workflow in the repository's Actions tab, press Run workflow and tick the box.

## Setting it up

Everything here is free: GitHub Actions in a public repository, and the Workers Free plan. The workflow needs a token that may change the site, which only someone with the Cloudflare account can make, as its value must never go through anyone else or any chat:

1. In Cloudflare's dashboard, open [Account API tokens](https://dash.cloudflare.com/?to=/:account/settings/api-tokens) and select **Create token**.
2. Under **Permission policies**, pick the template **Edit Cloudflare Workers**. It makes more than one policy: in the one for domains, choose **Specified Domains** and only `dreamports.net`.
3. Leave **Token expiration** at **No expiration**, as the site stops updating itself on the day a token ends, and **Client IP address filtering** empty, as GitHub's machines have no fixed address.
4. Select **Review token**, then **Create token**, and copy its value, which is shown only once.
5. In this repository's Settings, Secrets and variables, Actions, [add a repository secret](https://github.com/motherbyte/dreamports/settings/secrets/actions/new) named `CLOUDFLARE_API_TOKEN` with that value.
6. Run the workflow by hand with its box ticked, as above. It puts `main` live, which shows that the token works.
7. In Cloudflare's dashboard, open Workers & Pages, the `dreamports` Worker, Settings, then Builds. If a repository is connected there, select **Disconnect**, as Cloudflare would otherwise build every merge too and put it live over this one.

Without the token nothing goes live, and the workflow says so in an issue. The token can change the live site, so it's only in the one step that deploys, on code from `main`, never on a pull request's. If it's ever seen where it shouldn't be, delete it in Cloudflare and make a new one.

## Trying a change

`npm run check` tests what's wrong with a page's cards, when `main` is put live and when an issue opens, and whole runs against a stand-in for the site and GitHub, in `.github/live-site/test.mjs`. `npm run build` shows the card check, and `dist/build.json` the commit.
