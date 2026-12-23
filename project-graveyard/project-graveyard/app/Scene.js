export default function Scene() {
  return (
    <svg className="scene" viewBox="0 0 1000 220" preserveAspectRatio="xMidYMax slice" aria-hidden="true">
      <circle className="glow" cx="780" cy="80" r="75" fill="#f4ecc2" opacity=".15" />
      <circle cx="780" cy="80" r="48" fill="#f4ecc2" />
      <g fill="#d9cf9f"><circle cx="765" cy="68" r="9" /><circle cx="797" cy="94" r="6" /></g>
      <g className="bats" fill="#07070f">
        <path id="bat" d="M0 0q10-12 20 0q5-8 8 0q3-8 8 0q10-12 20 0q-14-2-18 10q-6-8-10 2q-4-10-10-2q-4-12-18-10z" />
        <use href="#bat" x="90" y="-30" />
      </g>
      <path d="M0 190q250-60 500-10t500-20v60H0z" fill="#171a33" />
      <g stroke="#07070f" strokeWidth="9" fill="none" strokeLinecap="round">
        <path d="M130 220q10-70-5-130m2 50q-30-10-45-45m48 15q25-15 30-50m-5 22l30-8M84 98l-22-4" />
      </g>
      <path stroke="#07070f" strokeWidth="4" d="M600 220v-55m30 55v-55m30 55v-55m30 55v-55m30 55v-55M590 180h140" />
    </svg>
  );
}
