"use client";
import { useRouter } from "next/navigation";
import { useEffect } from "react";

export default function Live() {
  const router = useRouter();
  useEffect(() => {
    const t = setInterval(() => { if (!document.hidden) router.refresh(); }, 8000);
    return () => clearInterval(t);
  }, [router]);
  return null;
}
