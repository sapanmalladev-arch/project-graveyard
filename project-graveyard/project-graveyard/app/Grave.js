import { flower, remove } from "./actions";

const shapes = [
  "M10 300V100C10-20 210-20 210 100V300Z",
  "M10 300V110Q30 40 110 6Q190 40 210 110V300Z",
  "M10 300V60H45Q50 12 110 10Q170 12 175 60H210V300Z",
];

export default function Grave({ g, owner }) {
  return (
    <article>
      <div className="stone">
        <svg viewBox="0 0 220 300" preserveAspectRatio="none" aria-hidden="true">
          <path d={shapes[g.id % 3]} fill="url(#rock)" stroke="#4b5066" strokeWidth="5" />
          <path d="M175 75l-14 22 10 14-12 26M30 250l16-12 4-18" fill="none" stroke="#4b5066" strokeWidth="2" />
          <path d="M10 300q8-40 14-8q8-30 14 0q10-18 16 8zM160 300q10-26 16-6q8-44 16-4q10-24 18 10z" fill="#4f7a4a" />
        </svg>
        <div className="words">
          <span className="rip">R.I.P.</span>
          <h2><a href={`/grave/${g.id}`}>{g.name}</a></h2>
          <p>{g.stack}</p>
          <p><em>“{g.cause}”</em></p>
          <p>{new Date(g.died).toLocaleDateString("en-GB")}</p>
        </div>
      </div>
      <form action={flower}>
        <input type="hidden" name="id" value={g.id} />
        <button aria-label={`Leave a flower for ${g.name}`}><span key={g.flowers} className="pop">🌸</span> {g.flowers}</button>
      </form>
      {owner && g.owner === owner && (
        <form action={remove}>
          <input type="hidden" name="id" value={g.id} />
          <button className="quiet">Remove grave</button>
        </form>
      )}
    </article>
  );
}
