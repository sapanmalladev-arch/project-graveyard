import { cookies } from "next/headers";
import { db } from "../lib/db";
import { bury } from "./actions";
import Grave from "./Grave";
import Live from "./Live";
import Scene from "./Scene";

export const dynamic = "force-dynamic";

const messages = {
  buried: "Your project has been buried.",
  invalid: "Fill in all three fields.",
  links: "Links aren’t allowed.",
  slow: "You’ve buried five projects this hour. Try again later.",
  dupe: "That project is already buried.",
};

export default async function Page({ searchParams }) {
  const { mine, msg, q = "" } = await searchParams;
  const owner = (await cookies()).get("owner")?.value ?? null;
  const sql = await db();
  const like = `%${String(q).slice(0, 80)}%`;
  const graves = mine
    ? await sql`SELECT * FROM graves WHERE owner = ${owner} ORDER BY died DESC`
    : await sql`SELECT * FROM graves WHERE name ILIKE ${like} OR stack ILIKE ${like} OR cause ILIKE ${like} ORDER BY died DESC LIMIT 60`;
  const causes = await sql`SELECT lower(cause) AS cause, count(*)::int AS n FROM graves GROUP BY 1 ORDER BY n DESC, 1 LIMIT 3`;

  return (
    <main>
      <Live />
      <Scene />
      <h1>Project Graveyard</h1>
      <p>Lay your abandoned side projects to rest.</p>

      <form action={bury} className="row">
        <input name="name" placeholder="Project name" aria-label="Project name" maxLength={80} required />
        <input name="stack" placeholder="Tech stack" aria-label="Tech stack" maxLength={80} required />
        <input name="cause" placeholder="Cause of death" aria-label="Cause of death" maxLength={80} required />
        <input name="website" className="trap" tabIndex={-1} autoComplete="off" aria-hidden="true" />
        <button>Bury project</button>
      </form>
      {Object.hasOwn(messages, msg) && <p role="status">{messages[msg]}</p>}

      <nav>
        <a href="/">All graves</a>
        <a href="/?mine=1">Your graves</a>
      </nav>
      <form className="row">
        <input name="q" defaultValue={q} placeholder="Search name, stack or cause" aria-label="Search graves" />
        <button>Search</button>
      </form>

      {graves.length === 0 && <p>No graves found.</p>}
      <section className="yard">
        {graves.map((g) => <Grave key={g.id} g={g} owner={owner} />)}
      </section>

      {causes.length > 0 && (
        <>
          <h2>Top causes of death</h2>
          {causes.map((c) => <p key={c.cause}>{c.cause}: {c.n}</p>)}
        </>
      )}
    </main>
  );
}
