# Community library server

The server behind the app's **Community** window: players browse what others published and add it to their own
library, and publish their own outfits, body types and outfit + body sets. Publishing, reporting and deleting need a
Discord sign-in, and only members of your Discord server can sign in. Browsing needs nothing.

It's a [Cloudflare Worker](https://developers.cloudflare.com/workers/) with a [D1](https://developers.cloudflare.com/d1/)
database: no server to look after, and the free plan covers a community this size (100,000 requests a day, 5 GB of
database). Nothing secret is in this folder.

## What it does

| | |
| --- | --- |
| Browse | `GET /api/posts?kind=&who=&q=&sort=new\|popular&page=`: newest or most added first, 30 a page |
| Add to my library | `GET /api/posts/<id>`: the share code (counted as one "added") |
| Publish | `POST /api/posts {code, description}`: signed in; the code is checked exactly as the app checks it; the same outfit or body can't be published twice; 20 a day per person; no links in descriptions |
| Delete | `DELETE /api/posts/<id>`: your own, or any post for an admin |
| Report | `POST /api/posts/<id>/report {reason}`: signed in; three people reporting a post takes it out of the list until an admin restores it |
| Admins | `GET /api/admin/reports`, `POST /api/admin/posts/<id>/restore`, `POST /api/admin/users/<id>/ban {banned}`: a ban signs the person out, stops them signing in and hides their posts |
| Sign-in | `/auth/login` and `/auth/callback`: Discord, scopes `identify` and `guilds.members.read` (to see they're in your server). The app gets a token for 30 days; the server keeps only its SHA-256 |

## Setting it up (about 20 minutes, once)

You need a Cloudflare account (free) and Node.js 20 or newer on your PC. Run the commands in this `server` folder.

### 1. The Discord application

1. Open the [Discord Developer Portal](https://discord.com/developers/applications) and press **New Application**.
   Name it "Outfit & Body Manager".
2. Open **OAuth2**. Copy the **Client ID**. Press **Reset Secret** and copy the **Client Secret** (keep it private:
   it goes only into step 3's `wrangler secret put`, never into a file).
3. Under **Redirects**, add `https://<your worker address>/auth/callback` once you know the address (step 3 prints
   it). Save.
4. Your server's ID: in Discord, Settings > Advanced > turn on **Developer Mode**, then right-click your server's icon
   > **Copy Server ID**. Your own user ID the same way (right-click your name > **Copy User ID**): you're the first
   admin.

### 2. The database

```
npx wrangler login
npx wrangler d1 create obm-community
```

Copy the `database_id` it prints into `wrangler.toml`, then make the tables:

```
npx wrangler d1 execute obm-community --remote --file=schema.sql
```

### 3. The settings and the first deploy

In `wrangler.toml`, under `[vars]`, fill in `DISCORD_CLIENT_ID`, `DISCORD_GUILD_ID` and `ADMIN_IDS` (your user ID;
more admins separated by commas). Then:

```
npx wrangler secret put DISCORD_CLIENT_SECRET
npx wrangler deploy
```

`deploy` prints the address (like `https://obm-community.<your-name>.workers.dev`). Put it in `wrangler.toml` as
`PUBLIC_URL` (no slash at the end), add `<that address>/auth/callback` to the Discord application's Redirects (step
1.3), and run `npx wrangler deploy` once more. Opening the address in a browser should show `"setup":true`.

### 4. The app

Put the address in `app/omcore.py`:

```python
COMMUNITY_URL = "https://obm-community.<your-name>.workers.dev"
```

and release a new version as usual (VERSION, CHANGELOG, push to main). Until then, one PC can try it by adding
`"community_url": "<the address>"` to `%APPDATA%\OutfitBodyManager\config.json`.

## Running the tests

```
npm test                       # the server against a test database and a fake Discord (Node 22)
python ../app/test_community.py   # the app's client against this server's code
```

## Moderating

Sign in to the app with an admin's Discord account: the Community window shows **Reports**, with **Restore** and
**Ban the author**, and **Delete** on every post. To change admins, edit `ADMIN_IDS` and `npx wrangler deploy`.
To look at the database directly: `npx wrangler d1 execute obm-community --remote --command "SELECT ..."`.
