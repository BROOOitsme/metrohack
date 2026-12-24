const menu = document.querySelector(".menu");
const search = document.getElementById("search");
const about = document.getElementById("about");
const nothing = document.getElementById("nothing");
const tabs = [...menu.querySelectorAll(".tab")];
const rows = [...menu.querySelectorAll("li")];

// On a phone the tabs are one long column, so they start closed.
const phone = matchMedia("(max-width: 38rem)");
const resting = () => tabs.forEach((tab) => { tab.open = !phone.matches; });
resting();
phone.addEventListener("change", resting);

menu.addEventListener("click", (event) => {
  const row = event.target.closest("button");
  if (!row) return;
  row.setAttribute("aria-pressed", row.getAttribute("aria-pressed") !== "true");
  const name = document.createElement("strong");
  name.textContent = row.textContent;
  const text = document.createElement("span");
  text.append(name, ": " + row.dataset.text + ("cheat" in row.dataset ? " " + menu.dataset.cheatNote : ""));
  about.replaceChildren(text);
});

search.addEventListener("input", () => {
  const wanted = search.value.trim().toLowerCase();
  for (const row of rows) row.hidden = !row.textContent.toLowerCase().includes(wanted);
  let any = false;
  for (const tab of tabs) {
    const match = !!tab.querySelector("li:not([hidden])");
    tab.hidden = !match;
    any ||= match;
  }
  nothing.hidden = any;
  if (wanted) tabs.forEach((tab) => { tab.open = true; });
  else resting();
});

// Typing searches without clicking the box first, while the menu is on screen.
let visible = false;
document.addEventListener("keydown", (event) => {
  const typing = event.target.closest("input, textarea");
  if (!visible || typing || event.ctrlKey || event.metaKey || event.altKey) return;
  if (/^[\p{L}\p{N}]$/u.test(event.key)) search.focus({ preventScroll: true });
});

// The tabs fly in from random sides, as they do when the mod's menu opens.
for (const tab of tabs) {
  const side = Math.floor(Math.random() * 4);
  const along = Math.random() * 60 - 30;
  const from = [[along, -110], [110, along], [along, 110], [-110, along]][side];
  tab.style.setProperty("--from-x", from[0] + "vw");
  tab.style.setProperty("--from-y", from[1] + "vh");
}
menu.classList.add("waiting");
new IntersectionObserver((entries) => {
  visible = entries[0].isIntersecting;
  if (visible) requestAnimationFrame(() => menu.classList.remove("waiting"));
}).observe(menu);

// The download starts as usual. This only says what Windows shows when the installer is opened.
const warning = document.getElementById("warning");
for (const link of document.querySelectorAll('a[href$="Installer.exe"]')) {
  link.addEventListener("click", () => warning.showModal());
}
warning.addEventListener("click", (event) => { if (event.target === warning) warning.close(); });
