import { createRouter, createWebHistory } from "vue-router";
import HomeView from "../views/HomeView.vue";
import LogView from "../views/LogView.vue";
import SetupView from "../views/SetupView.vue";

const routes = [
  { path: "/", redirect: "/dashboard/boiler" },
  { path: "/dashboard/:tab", component: HomeView },
  { path: "/setup", component: SetupView },
  { path: "/out", component: () => import("../views/LiveView.vue") },
  { path: "/about", component: () => import("../views/AboutView.vue") },
  { path: "/logs", component: LogView },
  { path: "/heizplan", redirect: "/dashboard/tagesplan" },
  { path: "/energie", redirect: "/energie/bilanz" },
  { path: "/energie/bilanz", component: () => import("../views/EnergyView.vue") },
  { path: "/energie/netzbezug", component: () => import("../views/EnergyView.vue") },
  { path: "/energie/verlauf", component: () => import("../views/EnergyView.vue") },
  { path: "/energie/prognose", component: () => import("../views/EnergyView.vue") },
  { path: "/netzbezug", redirect: "/energie/netzbezug" },
  { path: "/netzbezug/verlauf", redirect: "/energie/verlauf" },
];

const router = createRouter({
  history: createWebHistory(),
  routes,
});

/* const router = createRouter({
  history: createWebHistory(process.env.BASE_URL),
  routes,
}); */

export default router;
