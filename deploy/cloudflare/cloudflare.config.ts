import { defineConfig } from "cf/config";

export default defineConfig({
	worker: {
		name: "todi18n",
		compatibilityDate: "2027-01-01",
		workersDev: false,
		previewUrls: false,
		domains: [
			"play.todi18n.com",
		],
	},
});
