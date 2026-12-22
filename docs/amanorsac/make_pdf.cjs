// Prints brief.html to the one-page PDF (needs Playwright).
const { chromium } = require("playwright"), path = require("path");
(async () => {
  const b = await chromium.launch(), p = await b.newPage();
  await p.goto("file://" + path.join(__dirname, "brief.html"));
  await p.pdf({ path: path.join(__dirname, "AMANORSAC_ASAPH_CHOIR_ONE_PAGE_BRIEF.pdf"), preferCSSPageSize: true, printBackground: true });
  await b.close();
})();
