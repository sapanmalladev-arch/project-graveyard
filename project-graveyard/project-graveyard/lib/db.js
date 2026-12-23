import { neon } from "@neondatabase/serverless";

let ready;

async function setup(sql) {
  await sql`CREATE TABLE IF NOT EXISTS graves (
    id SERIAL PRIMARY KEY, name TEXT NOT NULL, stack TEXT NOT NULL, cause TEXT NOT NULL,
    flowers INT NOT NULL DEFAULT 0, died TIMESTAMPTZ NOT NULL DEFAULT now())`;
  await sql`ALTER TABLE graves ADD COLUMN IF NOT EXISTS owner TEXT`;
  await sql`CREATE TABLE IF NOT EXISTS hits (ip TEXT NOT NULL, at TIMESTAMPTZ NOT NULL DEFAULT now())`;
  await sql`CREATE TABLE IF NOT EXISTS blooms (grave INT NOT NULL, ip TEXT NOT NULL, PRIMARY KEY (grave, ip))`;
}

export async function db() {
  const sql = neon(process.env.DATABASE_URL);
  ready ??= setup(sql).catch((e) => { ready = undefined; throw e; });
  await ready;
  return sql;
}
