# Project Graveyard

## Deploy
1. Push this folder to a new GitHub repo.
2. In Vercel, import the repo.
3. In the project's Storage tab, add Neon (Postgres). This sets DATABASE_URL.
4. Redeploy.

## Run locally
    npm install
    npx vercel link
    npx vercel env pull .env.local
    npm run dev
