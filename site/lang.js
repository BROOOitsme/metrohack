// French speakers go to the French page, unless they picked a language with the link at the top.
{
  const read = () => { try { return localStorage.getItem("language"); } catch { return null; } };
  const page = document.documentElement.lang;
  const first = (navigator.languages ?? [navigator.language]).map((l) => l.slice(0, 2).toLowerCase()).find((l) => l === "fr" || l === "en");
  if (page === "en" && (read() ?? first) === "fr") location.replace("fr/" + location.hash);
  addEventListener("click", (event) => {
    const link = event.target.closest?.("[data-language]");
    if (link) try { localStorage.setItem("language", link.dataset.language); } catch { /* it still works for this visit */ }
  });
}
