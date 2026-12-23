"use server";
import { createHash } from "node:crypto";
import { cookies, headers } from "next/headers";
import { revalidatePath } from "next/cache";
import { redirect } from "next/navigation";
import { db } from "../lib/db";

async function visitor() {
  const ip = (await headers()).get("x-forwarded-for")?.split(",")[0].trim() || "local";
  return createHash("sha256").update(ip + process.env.DATABASE_URL).digest("hex");
}

export async function bury(form) {
  const [name, stack, cause] = ["name", "stack", "cause"].map((k) =>
    String(form.get(k) || "").trim().replace(/\s+/g, " ").slice(0, 80));
  // "website" is a hidden trap field that only bots fill in
  if (form.get("website") || !name || !stack || !cause) redirect("/?msg=invalid");
  if (/https?:|www\./i.test(name + stack + cause)) redirect("/?msg=links");

  const sql = await db();
  const ip = await visitor();
  const [{ n }] = await sql`SELECT count(*)::int AS n FROM hits WHERE ip = ${ip} AND at > now() - interval '1 hour'`;
  if (n >= 5) redirect("/?msg=slow");
  const dupe = await sql`SELECT 1 FROM graves WHERE lower(name) = lower(${name}) AND lower(cause) = lower(${cause})`;
  if (dupe.length) redirect("/?msg=dupe");

  const jar = await cookies();
  const owner = jar.get("owner")?.value || crypto.randomUUID();
  jar.set("owner", owner, {
    httpOnly: true, secure: process.env.NODE_ENV === "production",
    sameSite: "lax", maxAge: 60 * 60 * 24 * 365,
  });
  await sql`INSERT INTO hits (ip) VALUES (${ip})`;
  await sql`INSERT INTO graves (name, stack, cause, owner) VALUES (${name}, ${stack}, ${cause}, ${owner})`;
  revalidatePath("/");
  redirect("/?msg=buried");
}

export async function flower(form) {
  const id = Number(form.get("id"));
  if (!Number.isInteger(id)) return;
  const sql = await db();
  const added = await sql`INSERT INTO blooms (grave, ip) VALUES (${id}, ${await visitor()}) ON CONFLICT DO NOTHING RETURNING grave`;
  if (added.length) await sql`UPDATE graves SET flowers = flowers + 1 WHERE id = ${id}`;
  revalidatePath("/", "layout");
}

export async function remove(form) {
  const owner = (await cookies()).get("owner")?.value;
  if (!owner) return;
  const sql = await db();
  await sql`DELETE FROM graves WHERE id = ${Number(form.get("id"))} AND owner = ${owner}`;
  revalidatePath("/", "layout");
  redirect("/?mine=1");
}
