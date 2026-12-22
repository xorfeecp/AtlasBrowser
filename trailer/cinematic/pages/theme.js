if(/dark/.test(location.search))document.documentElement.classList.add('dark');
(function(){var t=new URLSearchParams(location.search).get('t');if(t)document.addEventListener('DOMContentLoaded',function(){document.title=t})})();
