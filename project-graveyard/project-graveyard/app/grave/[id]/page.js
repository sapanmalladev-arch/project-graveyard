import { cookies } from "next/headers";
import { notFound } from "next/navigation";
import { db } from "../../../lib/db";
import Grave from "../../Grave";

export default async function Page({ params }) {
  const id = Number((await params).id);
  if (!Number.isInteger(id) || id < 1 || id > 2147483647) notFound();
  const sql = await db();
  const [g] = await sql`SELECT * FROM graves WHERE id = ${id}`;
  if (!g) notFound();
  return (
    <main>
      <p><a href="/">Back to the graveyard</a></p>
      <section className="yard one"><Grave g={g} owner={(await cookies()).get("owner")?.value} /></section>
      <p>Copy this page’s address to share the grave.</p>
    </main>
  );
}
