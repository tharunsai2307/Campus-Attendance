import { initializeApp } from "firebase/app";
import { getAnalytics, isSupported, logEvent, type Analytics } from "firebase/analytics";
import {
  initializeFirestore,
  persistentLocalCache,
  persistentMultipleTabManager,
} from "firebase/firestore";

const firebaseConfig = {
  apiKey: "AIzaSyCvEbO7FGxLNs2DvSZd1PUVJ4WIM1RqyGI",
  authDomain: "attendance-smart-a00fa.firebaseapp.com",
  projectId: "attendance-smart-a00fa",
  storageBucket: "attendance-smart-a00fa.firebasestorage.app",
  messagingSenderId: "693790498169",
  appId: "1:693790498169:web:9baba41225eabfa246a3a8",
  measurementId: "G-2LYWT6SKEG",
};

const app = initializeApp(firebaseConfig);

const db = initializeFirestore(app, {
  experimentalAutoDetectLongPolling: true,
  localCache: persistentLocalCache({
    tabManager: persistentMultipleTabManager(),
  }),
});

let analyticsInstance: Analytics | null = null;

isSupported()
  .then((supported) => {
    if (supported) {
      analyticsInstance = getAnalytics(app);
    }
  })
  .catch(() => {
    analyticsInstance = null;
  });

export function trackPageView(pageName: string): void {
  if (analyticsInstance) {
    try {
      logEvent(analyticsInstance, "page_view", { page_title: pageName });
    } catch {
      // Ignore analytics errors in offline/blocked environments
    }
  }
}

export { app, db, analyticsInstance as analytics };
