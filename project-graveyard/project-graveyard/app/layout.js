import "@fontsource/grenze-gotisch/700.css";
import "@fontsource/alegreya/400.css";
import "@fontsource/alegreya/400-italic.css";
import "./globals.css";

export const metadata = {
  title: "Project Graveyard",
  description: "Lay your abandoned side projects to rest.",
};

export default function Layout({ children }) {
  return (
    <html lang="en">
      <body>
        <svg width="0" height="0" aria-hidden="true">
          <linearGradient id="rock" x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stopColor="#c9ccd8" /><stop offset="1" stopColor="#7d8298" />
          </linearGradient>
        </svg>
        <div className="fog" />
        {children}
      </body>
    </html>
  );
}
