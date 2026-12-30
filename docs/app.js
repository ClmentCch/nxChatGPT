/* Interface du convertisseur NRO -> NSP.
 * Aucune donnée ne quitte l'appareil : tout est lu, converti et téléchargé localement.
 */
(function () {
  'use strict';

  var $ = function (id) { return document.getElementById(id); };

  var state = {
    keysText: null,
    keysName: '',
    nroBytes: null,
    nroName: '',
    nroOk: false,
    busy: false,
    assets: null,
    assetsPromise: null,
    resultUrl: null
  };

  var els = {
    btnKeys: $('btnKeys'),
    inputKeys: $('inputKeys'),
    keysPicked: $('keysPicked'),
    btnNro: $('btnNro'),
    inputNro: $('inputNro'),
    nroPicked: $('nroPicked'),
    btnConvert: $('btnConvert'),
    progress: $('progress'),
    bar: $('bar'),
    status: $('status'),
    error: $('error'),
    result: $('result'),
    resultInfo: $('resultInfo'),
    btnDownload: $('btnDownload')
  };

  function formatSize(bytes) {
    if (bytes < 1024) return bytes + ' octets';
    if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' Ko';
    return (bytes / (1024 * 1024)).toFixed(2) + ' Mo';
  }

  function showError(message) {
    els.error.textContent = message;
    els.error.hidden = false;
  }

  function clearError() {
    els.error.textContent = '';
    els.error.hidden = true;
  }

  function setStatus(text) {
    els.status.textContent = text || '';
  }

  function setProgress(percent, label) {
    var p = Math.max(0, Math.min(100, Math.round(percent)));
    els.progress.hidden = false;
    els.bar.style.width = p + '%';
    if (label) setStatus(label + '…');
  }

  function refreshConvertButton() {
    els.btnConvert.disabled = !(state.keysText && state.nroBytes && !state.busy);
  }

  function resetResult() {
    if (state.resultUrl) {
      URL.revokeObjectURL(state.resultUrl);
      state.resultUrl = null;
    }
    els.result.hidden = true;
    els.btnDownload.removeAttribute('href');
    els.btnDownload.removeAttribute('download');
    els.resultInfo.textContent = '';
  }

  function setBusy(busy) {
    state.busy = busy;
    els.btnConvert.disabled = busy || !(state.keysText && state.nroBytes);
    els.btnConvert.textContent = busy ? 'Conversion en cours…' : 'Convertir';
    els.btnKeys.disabled = busy;
    els.btnNro.disabled = busy;
    els.inputKeys.disabled = busy;
    els.inputNro.disabled = busy;
  }

  function loadAssets() {
    if (state.assets) return Promise.resolve(state.assets);
    if (state.assetsPromise) return state.assetsPromise;
    var files = ['hbl.nso', 'hbl.npdm', 'icon.jpg'];
    state.assetsPromise = Promise.all(files.map(function (name) {
      return fetch('assets/' + name).then(function (res) {
        if (!res.ok) throw new Error('Ressource manquante : ' + name);
        return res.arrayBuffer();
      }).then(function (buf) {
        return new Uint8Array(buf);
      });
    })).then(function (parts) {
      state.assets = {
        loaderNso: parts[0],
        loaderNpdm: parts[1],
        icon: parts[2]
      };
      return state.assets;
    }).catch(function (err) {
      state.assetsPromise = null;
      throw new Error('Impossible de charger les ressources du convertisseur (' + (err && err.message ? err.message : 'erreur réseau') + ').');
    });
    return state.assetsPromise;
  }

  // Démarre le chargement des ressources dès l'ouverture de la page.
  loadAssets().catch(function () { /* l'erreur sera affichée au moment de convertir */ });

  els.btnKeys.addEventListener('click', function () {
    if (!state.busy) els.inputKeys.click();
  });

  els.btnNro.addEventListener('click', function () {
    if (!state.busy) els.inputNro.click();
  });

  els.inputKeys.addEventListener('change', function () {
    var file = els.inputKeys.files && els.inputKeys.files[0];
    if (!file) return;
    clearError();
    resetResult();
    file.text().then(function (text) {
      state.keysText = text;
      state.keysName = file.name;
      els.keysPicked.textContent = file.name + ' · ' + formatSize(file.size);
      els.keysPicked.classList.add('ok');
      // Vérifie tout de suite que les clés nécessaires sont présentes.
      try {
        NspConverter.parseProdKeys(text);
        setStatus('Fichier prod.keys valide.');
      } catch (err) {
        showError(err && err.message ? err.message : String(err));
        state.keysText = null;
        els.keysPicked.classList.remove('ok');
        els.keysPicked.textContent = file.name + ' (clés manquantes)';
      }
      refreshConvertButton();
    }).catch(function () {
      showError('Lecture du fichier prod.keys impossible.');
    });
  });

  els.inputNro.addEventListener('change', function () {
    var file = els.inputNro.files && els.inputNro.files[0];
    if (!file) return;
    clearError();
    resetResult();
    file.arrayBuffer().then(function (buf) {
      var bytes = new Uint8Array(buf);
      state.nroBytes = bytes;
      state.nroName = file.name;
      els.nroPicked.textContent = file.name + ' · ' + formatSize(file.size);
      if (bytes.length >= 0x14 && bytes[0x10] === 0x4E && bytes[0x11] === 0x52 && bytes[0x12] === 0x4F && bytes[0x13] === 0x30) {
        state.nroOk = true;
        els.nroPicked.classList.add('ok');
        setStatus('Fichier NRO valide.');
      } else {
        state.nroOk = false;
        state.nroBytes = null;
        els.nroPicked.classList.remove('ok');
        els.nroPicked.textContent = file.name + ' (pas un NRO valide)';
        showError('Ce fichier n\'est pas un NRO valide (en-tête « NRO0 » introuvable).');
      }
      refreshConvertButton();
    }).catch(function () {
      showError('Lecture du fichier NRO impossible.');
    });
  });

  els.btnConvert.addEventListener('click', function () {
    if (state.busy) return;
    if (!state.keysText) { showError('Choisis d\'abord le fichier prod.keys.'); return; }
    if (!state.nroBytes) { showError('Choisis ensuite le fichier .nro.'); return; }
    if (typeof NspConverter === 'undefined') { showError('Le moteur de conversion n\'est pas chargé.'); return; }
    if (!window.crypto || !window.crypto.subtle) {
      showError('Ce navigateur ne fournit pas le chiffrement nécessaire. Ouvre le site en HTTPS dans un navigateur récent (Chrome, Firefox, Edge, Safari).');
      return;
    }

    clearError();
    resetResult();
    setBusy(true);
    setProgress(1, 'Préparation');

    var keys;
    try {
      keys = NspConverter.parseProdKeys(state.keysText);
    } catch (err) {
      showError(err && err.message ? err.message : String(err));
      setBusy(false);
      setStatus('');
      els.progress.hidden = true;
      return;
    }

    loadAssets().then(function (assets) {
      return NspConverter.convertNroToNsp({
        nro: state.nroBytes,
        nroName: state.nroName,
        keys: keys,
        loaderNso: assets.loaderNso,
        loaderNpdm: assets.loaderNpdm,
        icon: assets.icon,
        onProgress: function (percent, label) {
          setProgress(percent, label);
        }
      });
    }).then(function (res) {
      resetResult();
      var blob = new Blob([res.nsp], { type: 'application/octet-stream' });
      state.resultUrl = URL.createObjectURL(blob);
      els.btnDownload.href = state.resultUrl;
      els.btnDownload.download = res.fileName;
      els.resultInfo.textContent = res.fileName + ' · ' + formatSize(res.nsp.length) + ' · Title ID 0x' + res.titleId + (res.signed ? '' : ' · non signé');
      els.result.hidden = false;
      setProgress(100, 'Terminé');
      setStatus('Conversion terminée. Ton fichier est prêt à être téléchargé.');
      els.result.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
    }).catch(function (err) {
      els.progress.hidden = true;
      setStatus('');
      showError('La conversion a échoué : ' + (err && err.message ? err.message : String(err)));
    }).then(function () {
      setBusy(false);
      refreshConvertButton();
    });
  });

  refreshConvertButton();
})();
