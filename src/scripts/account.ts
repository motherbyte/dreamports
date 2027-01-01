// A profile's page on the site (src/components/Account.astro): its card, which profile.ts fills, the mark the player
// picked, and Escape as the way back to the menu.
import './controls';
import './profile';
import { goTo } from '../../kit/gba/ui/steps.js';
import { showLogoKept } from './mark';

showLogoKept();
// the focus shows its place once keys are used
addEventListener('keydown', (e) => {
  document.documentElement.classList.add('keyed');
  if (e.key !== 'Escape' || e.defaultPrevented) return;
  e.preventDefault();
  goTo('/');
});
addEventListener('pointerdown', () => document.documentElement.classList.remove('keyed'));
document.querySelector('dialog.view')?.dispatchEvent(new Event('view-open'));
