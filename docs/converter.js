/* Moteur de conversion NRO -> NSP, 100 % côté navigateur.
 *
 * Le format NSP/CNMT/NCA/ROMFS/IVFC suit la structure produite par hacBrewPack
 * (The-4n, GPL-2.0) : ce fichier est donc distribué sous licence GPL-2.0.
 * Le chargeur embarqué dans le NSP (assets/hbl.nso) est dérivé de nx-hbloader
 * (switchbrew, licence ISC) : voir le README du dossier.
 *
 * Aucune clé API, aucune requête réseau : les clés prod.keys et le NRO restent
 * dans la mémoire du navigateur.
 */
(function (global) {
  'use strict';

  var subtle = global.crypto && global.crypto.subtle;
  var encoder = new TextEncoder();
  var decoder = new TextDecoder();

  var PUBLISHER = 'Homebrew';
  var SDK_VERSION = 0x000C1100;
  var RSA_PRIVATE_KEY_PEM = [
    '-----BEGIN RSA PRIVATE KEY-----',
    'MIIEowIBAAKCAQEAvVRzt+8mE7oE4RkmSh3ws4CGlBj7uhHkfwCpPFsn4TNVdLRo',
    'YYY17jQYWTtcOYPMcHxwUpgJyspGN8QGXEkJqY8jILv2eO0jBGtg7Br2afUBp6/x',
    'BOMT2RlYVX6H4a1UA19Hzmcn+T1hdDwS6oBYpi8rJSm0+q+yB34dueNkVsk4eKbj',
    'CNNKFi+XgyNBi41d57SPCrkcm/9tkagRorE8vLcFPcXcYOjdXH3L4XTXq7sxxytA',
    'I66erfSc4XunkoLifcbfMOB3gjGCoQs6GfaiAU3TwxewQ7hdoqvj5Gm9VyHqzeDF',
    '5mUTlmed2I6m4ELxbV1b0lUguR5ZEzwXwiVWxwIDAQABAoIBADvLYkijFOmCBGx7',
    'HualkhF+9AHt6gKYCAw8Tzaqq2uqZMDZAWZblsjGVzJHVxcrEvQruOW88srDG24d',
    'UMzwnEaa2ENMWclTS43nw9KNqWlJYd5t6LbcaLZWFNnbflq9/RybiPgdCDjlM9Qb',
    '7PV214iUuRGhnHDX8GgBYq4ErPnjQ7+Gv1ducpMYjZencLWCl4fFX86U0/MU0+Qf',
    'jKGegQTnk52aaeScbDOjjx5h+m0hkDNSfsmXTlvJt2c8wy/Yx+leVgCPjMC1nbft',
    'Ob1TlpjuEAKBOGt4+DkWwVmIlxilmx9wCTZnwvPKd7A0e0FGsdHnQienPrMqlgbl',
    'JPYwJuECgYEA6yLZHTfX3ebpzcdQQqmuHZtbOcs+EGRy24gAzd+9vCGKf0VtKSl9',
    '3oA3XBOe2C2TgSgbWFZ7v/2efWRjgwJta0BQlpkzkh6NUQa2LI2M3zgZwHCZ7Ihr',
    'skG73qZsMHOOv7VQz/wDp6AZNasfz21Mcyh4uFzpkb3NKLXqsJ9LeG8CgYEAziEb',
    'yBCuhCKq7YZt/cHlbCbi7HbCYbub0isOCUtV0qPsX+kVZdPS+oGLPq1905JKdAe9',
    'O+4SltCw6qn9RgYnCCVQ47SGHg7KO8Z5vdcNUiDvsQ+jNFlmM5QBuf1UV/Y+DV/Q',
    'fZdA06OeYxkfPuBMtjdS9qMKwm3OsCkiQasWQykCgYAqALieAoq6JfSgALmyntLu',
    'kQDzyv2UOg1Wb+4M2KnxAGDYKVO9pZ7Jb0f0V8DpRwLxcHOqDRDgE/MK3TL1hSp8',
    'nSmILWfL8081KSjDvqlqeoAHI1YrrZbnadyggkQTR6E5V69O5+rTN8MpFh+Bkzmz',
    '3IfsDxTeJvSOECkTUfFOWwKBgQDG/id3yMLxRRaGH5TnuNvmwNOpPC0DdL5E8tOm',
    'HVhI9X8oSDgkCY5Pz+fBJnOmYEAIK8B/rqG7ftSMdnbPtvjPYFbqvEgNlHGfq0e0',
    'AXwWoT1ETbhcvUFw4Z2ZE/rswAe/mZQI6o/mwLoTKRmE9byY3Gf3OgcVFDTI060C',
    'gEwJoQKBgHpOmtGum3JuLpPc+PTXZOe29tdWndkFWktjPoow60d+NO2jpTFuEpmW',
    'XRW35vXI8PqMCmHOQ8YU59aMN9juAnsJmPUxbAW5fZfvVwWUo0cTOenfT6syrEYO',
    'n5NEG+mY4WZaOFRNiZu8+4aJI1yycXMyA22iKcU8+nN/sMAJs3Nx',
    '-----END RSA PRIVATE KEY-----'
  ].join('\n');

  // ---------------------------------------------------------------------------
  // Erreurs et outils de base
  // ---------------------------------------------------------------------------

  function fail(message) {
    throw new Error(message);
  }

  function alignUp(value, alignment) {
    return Math.ceil(value / alignment) * alignment;
  }

  function concatBytes() {
    var total = 0;
    var i;
    for (i = 0; i < arguments.length; i++) total += arguments[i].length;
    var out = new Uint8Array(total);
    var offset = 0;
    for (i = 0; i < arguments.length; i++) {
      out.set(arguments[i], offset);
      offset += arguments[i].length;
    }
    return out;
  }

  function writeU16(buf, off, value) {
    buf[off] = value & 0xFF;
    buf[off + 1] = (value >>> 8) & 0xFF;
  }

  function writeU32(buf, off, value) {
    buf[off] = value & 0xFF;
    buf[off + 1] = (value >>> 8) & 0xFF;
    buf[off + 2] = (value >>> 16) & 0xFF;
    buf[off + 3] = (value >>> 24) & 0xFF;
  }

  function writeU64(buf, off, value) {
    var x = BigInt(value);
    for (var i = 0; i < 8; i++) {
      buf[off + i] = Number(x & 0xFFn);
      x >>= 8n;
    }
  }

  function hexToBytes(hex) {
    var out = new Uint8Array(hex.length >> 1);
    for (var i = 0; i < out.length; i++) {
      out[i] = parseInt(hex.substr(i * 2, 2), 16);
    }
    return out;
  }

  function bytesToHex(bytes) {
    var s = '';
    for (var i = 0; i < bytes.length; i++) {
      s += (bytes[i] < 16 ? '0' : '') + bytes[i].toString(16);
    }
    return s;
  }

  function randomBytes(length) {
    var out = new Uint8Array(length);
    global.crypto.getRandomValues(out);
    return out;
  }

  function compareBytes(a, b) {
    var n = Math.min(a.length, b.length);
    for (var i = 0; i < n; i++) {
      if (a[i] !== b[i]) return a[i] - b[i];
    }
    return a.length - b.length;
  }

  function base64ToBytes(b64) {
    var bin = global.atob(b64);
    var out = new Uint8Array(bin.length);
    for (var i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }

  // ---------------------------------------------------------------------------
  // Chiffrement (WebCrypto)
  // ---------------------------------------------------------------------------

  function requireCrypto() {
    if (!subtle) {
      fail('Ce navigateur ne fournit pas l\'API de chiffrement nécessaire (WebCrypto).');
    }
  }

  async function sha256(data) {
    requireCrypto();
    return new Uint8Array(await subtle.digest('SHA-256', data));
  }

  // AES-ECB sur des blocs de 16 octets (via AES-CBC avec IV nul, bloc par bloc).
  async function aesEcbEncrypt(key, data) {
    requireCrypto();
    var ck = await subtle.importKey('raw', key, { name: 'AES-CBC' }, false, ['encrypt']);
    var out = new Uint8Array(data.length);
    var zero = new Uint8Array(16);
    for (var off = 0; off < data.length; off += 16) {
      var enc = await subtle.encrypt({ name: 'AES-CBC', iv: zero }, ck, data.subarray(off, off + 16));
      // WebCrypto ajoute un bloc de bourrage PKCS#7 : on garde uniquement le bloc chiffré.
      out.set(new Uint8Array(enc).subarray(0, 16), off);
    }
    return out;
  }

  // AES-CTR avec un compteur de 16 octets (les 64 bits de poids faible sont incrémentés).
  async function aesCtrCrypt(key, counter16, data) {
    requireCrypto();
    var ck = await subtle.importKey('raw', key, { name: 'AES-CTR' }, false, ['encrypt']);
    var counter = new Uint8Array(16);
    counter.set(counter16, 0);
    var enc = await subtle.encrypt({ name: 'AES-CTR', counter: counter, length: 64 }, ck, data);
    return new Uint8Array(enc);
  }

  // AES-XTS (clé de 32 octets : 16 octets pour les données, 16 pour le tweak).
  // Le tweak de secteur est l'entier du secteur en big-endian sur 16 octets.
  async function aesXtsEncrypt(key32, data, startSector, sectorSize) {
    requireCrypto();
    var k1 = await subtle.importKey('raw', key32.subarray(0, 16), { name: 'AES-CBC' }, false, ['encrypt']);
    var k2 = await subtle.importKey('raw', key32.subarray(16, 32), { name: 'AES-CBC' }, false, ['encrypt']);
    var zero = new Uint8Array(16);

    async function ecbBlock(ck, block) {
      var enc = await subtle.encrypt({ name: 'AES-CBC', iv: zero }, ck, block);
      return new Uint8Array(enc).subarray(0, 16);
    }

    var out = new Uint8Array(data.length);
    var sector = BigInt(startSector);

    for (var off = 0; off < data.length; off += sectorSize, sector += 1n) {
      var tweakBytes = new Uint8Array(16);
      var s = sector;
      for (var i = 15; i >= 0; i--) {
        tweakBytes[i] = Number(s & 0xFFn);
        s >>= 8n;
      }
      var T = await ecbBlock(k2, tweakBytes);
      for (var j = 0; j < sectorSize; j += 16) {
        var pp = new Uint8Array(16);
        for (var b = 0; b < 16; b++) pp[b] = data[off + j + b] ^ T[b];
        var cc = await ecbBlock(k1, pp);
        for (var c = 0; c < 16; c++) out[off + j + c] = cc[c] ^ T[c];
        // T = T * alpha dans GF(2^128)
        var carry = T[15] & 0x80;
        for (var t = 15; t > 0; t--) T[t] = ((T[t] << 1) | (T[t - 1] >> 7)) & 0xFF;
        T[0] = ((T[0] << 1) & 0xFF) ^ (carry ? 0x87 : 0);
      }
    }
    return out;
  }

  // ---------------------------------------------------------------------------
  // Clé RSA (signature PSS de l'en-tête NCA + modulus ACID)
  // ---------------------------------------------------------------------------

  function derReadLength(bytes, pos) {
    var first = bytes[pos];
    if (first < 0x80) return { length: first, next: pos + 1 };
    var count = first & 0x7F;
    var length = 0;
    for (var i = 0; i < count; i++) length = (length * 256) + bytes[pos + 1 + i];
    return { length: length, next: pos + 1 + count };
  }

  function derLengthBytes(length) {
    if (length < 0x80) return [length];
    if (length < 0x100) return [0x81, length];
    return [0x82, (length >>> 8) & 0xFF, length & 0xFF];
  }

  function parsePkcs1(pkcs1) {
    if (pkcs1[0] !== 0x30) fail('Clé RSA interne invalide.');
    var seq = derReadLength(pkcs1, 1);
    var pos = seq.next;
    var integers = [];
    while (pos < seq.next + seq.length && integers.length < 2) {
      if (pkcs1[pos] !== 0x02) fail('Clé RSA interne invalide.');
      var lenInfo = derReadLength(pkcs1, pos + 1);
      var start = lenInfo.next;
      integers.push(pkcs1.subarray(start, start + lenInfo.length));
      pos = start + lenInfo.length;
    }
    if (integers.length < 2) fail('Clé RSA interne invalide.');
    var n = integers[1];
    while (n.length > 256 && n[0] === 0) n = n.subarray(1);
    if (n.length > 256) fail('Clé RSA interne invalide.');
    var modulus = new Uint8Array(256);
    modulus.set(n, 256 - n.length);
    return modulus;
  }

  function pkcs1ToPkcs8(pkcs1) {
    // PrivateKeyInfo : SEQUENCE { INTEGER 0, SEQUENCE { OID rsaEncryption, NULL }, OCTET STRING pkcs1 }
    var prefix = new Uint8Array([
      0x02, 0x01, 0x00,
      0x30, 0x0D,
      0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01,
      0x05, 0x00,
      0x04
    ]);
    var octetLen = derLengthBytes(pkcs1.length);
    var innerLen = prefix.length + octetLen.length + pkcs1.length;
    var seqLen = derLengthBytes(innerLen);
    var out = new Uint8Array(1 + seqLen.length + innerLen);
    var off = 0;
    out[off++] = 0x30;
    out.set(seqLen, off); off += seqLen.length;
    out.set(prefix, off); off += prefix.length;
    out.set(octetLen, off); off += octetLen.length;
    out.set(pkcs1, off);
    return out;
  }

  var rsaCache = null;

  function getRsaMaterial() {
    if (rsaCache) return rsaCache;
    try {
      var body = RSA_PRIVATE_KEY_PEM.replace(/-----[^-]+-----/g, '').replace(/\s+/g, '');
      var pkcs1 = base64ToBytes(body);
      var modulus = parsePkcs1(pkcs1);
      rsaCache = { pkcs1: pkcs1, pkcs8: pkcs1ToPkcs8(pkcs1), modulus: modulus, pkcs8Key: null };
    } catch (e) {
      rsaCache = { pkcs1: null, pkcs8: null, modulus: null, pkcs8Key: null };
    }
    return rsaCache;
  }

  async function rsaPssSign(pkcs8Der, message) {
    requireCrypto();
    if (!subtle.importKey || !subtle.sign) return null;
    if (!rsaCache.pkcs8Key) {
      rsaCache.pkcs8Key = await subtle.importKey(
        'pkcs8',
        pkcs8Der,
        { name: 'RSA-PSS', hash: 'SHA-256' },
        false,
        ['sign']
      );
    }
    var sig = await subtle.sign({ name: 'RSA-PSS', saltLength: 32 }, rsaCache.pkcs8Key, message);
    return new Uint8Array(sig);
  }

  // ---------------------------------------------------------------------------
  // prod.keys
  // ---------------------------------------------------------------------------

  function parseProdKeys(text) {
    if (typeof text !== 'string' || !text.trim()) {
      fail('Le fichier prod.keys est vide.');
    }
    var found = {};
    var lines = text.split(/\r?\n/);
    for (var i = 0; i < lines.length; i++) {
      var line = lines[i].trim();
      if (!line || line.charAt(0) === '#') continue;
      var m = line.match(/^([A-Za-z0-9_]+)\s*[=,]\s*([0-9A-Fa-f]+)\s*$/);
      if (m) found[m[1].toLowerCase()] = m[2].toLowerCase();
    }
    var headerKey = found.header_key;
    var keyAreaKey = found.key_area_key_application_00;
    if (!headerKey || headerKey.length !== 64) {
      fail('Clé « header_key » absente ou invalide dans prod.keys (64 caractères hexadécimaux attendus).');
    }
    if (!keyAreaKey || keyAreaKey.length !== 32) {
      fail('Clé « key_area_key_application_00 » absente ou invalide dans prod.keys (32 caractères hexadécimaux attendus).');
    }
    return {
      headerKey: hexToBytes(headerKey),
      keyAreaKey: hexToBytes(keyAreaKey)
    };
  }

  // ---------------------------------------------------------------------------
  // PFS0
  // ---------------------------------------------------------------------------

  function buildPfs0(files) {
    var names = files.map(function (f) { return encoder.encode(f.name); });
    var rawStrLen = 0;
    for (var i = 0; i < names.length; i++) rawStrLen += names[i].length + 1;
    var strTableLen = alignUp(rawStrLen, 0x20);
    var headerLen = 0x10 + 0x18 * files.length + strTableLen;
    var dataLen = 0;
    for (i = 0; i < files.length; i++) dataLen += files[i].data.length;

    var out = new Uint8Array(headerLen + dataLen);
    writeU32(out, 0, 0x30534650); // "PFS0"
    writeU32(out, 4, files.length);
    writeU32(out, 8, strTableLen);
    writeU32(out, 12, 0);

    var entryPos = 0x10;
    var strBase = 0x10 + 0x18 * files.length;
    var strOff = 0;
    var dataOff = 0;
    for (i = 0; i < files.length; i++) {
      writeU64(out, entryPos, dataOff);
      writeU64(out, entryPos + 8, files[i].data.length);
      writeU32(out, entryPos + 16, strOff);
      writeU32(out, entryPos + 20, 0);
      entryPos += 0x18;

      out.set(names[i], strBase + strOff);
      strOff += names[i].length + 1;

      out.set(files[i].data, headerLen + dataOff);
      dataOff += files[i].data.length;
    }
    return out;
  }

  // ---------------------------------------------------------------------------
  // RomFS (fichiers à la racine uniquement)
  // ---------------------------------------------------------------------------

  function calcPathHash(parent, nameBytes) {
    var hash = (parent ^ 123456789) >>> 0;
    for (var i = 0; i < nameBytes.length; i++) {
      hash = ((hash >>> 5) | (hash << 27)) >>> 0;
      hash = (hash ^ nameBytes[i]) >>> 0;
    }
    return hash;
  }

  function romfsHashTableCount(entries) {
    if (entries < 3) return 3;
    if (entries < 19) return entries | 1;
    var count = entries;
    while (count % 2 === 0 || count % 3 === 0 || count % 5 === 0 || count % 7 === 0 ||
           count % 11 === 0 || count % 13 === 0 || count % 17 === 0) {
      count++;
    }
    return count;
  }

  function buildRomFs(files) {
    var list = files.map(function (f) {
      return { name: f.name, nameBytes: encoder.encode(f.name), data: f.data };
    });
    list.sort(function (a, b) { return compareBytes(a.nameBytes, b.nameBytes); });

    var n = list.length;
    var fileHashCount = romfsHashTableCount(n);
    var dirHashCount = romfsHashTableCount(1);

    var entryOffset = 0;
    var filePartitionSize = 0;
    var entries = list.map(function (f) {
      filePartitionSize = alignUp(filePartitionSize, 0x10);
      var dataOffset = filePartitionSize;
      filePartitionSize += f.data.length;
      var nameLen = f.nameBytes.length;
      var entryOffsetValue = entryOffset;
      entryOffset += 0x20 + alignUp(nameLen, 4);
      return {
        nameBytes: f.nameBytes,
        data: f.data,
        dataOffset: dataOffset,
        nameLen: nameLen,
        entryOffset: entryOffsetValue
      };
    });

    var fileTableSize = entryOffset;
    var dirTableSize = 0x18;
    var fileHashSize = 4 * fileHashCount;
    var dirHashSize = 4 * dirHashCount;

    var dirHashTableOfs = alignUp(0x200 + filePartitionSize, 4);
    var dirTableOfs = dirHashTableOfs + dirHashSize;
    var fileHashTableOfs = dirTableOfs + dirTableSize;
    var fileTableOfs = fileHashTableOfs + fileHashSize;
    var totalSize = fileTableOfs + fileTableSize;

    var img = new Uint8Array(totalSize);

    // En-tête RomFS (0x50 octets)
    writeU64(img, 0, 0x50);
    writeU64(img, 8, dirHashTableOfs);
    writeU64(img, 16, dirHashSize);
    writeU64(img, 24, dirTableOfs);
    writeU64(img, 32, dirTableSize);
    writeU64(img, 40, fileHashTableOfs);
    writeU64(img, 48, fileHashSize);
    writeU64(img, 56, fileTableOfs);
    writeU64(img, 64, fileTableSize);
    writeU64(img, 72, 0x200);

    var i;
    for (i = 0; i < entries.length; i++) {
      img.set(entries[i].data, 0x200 + entries[i].dataOffset);
    }

    var fileHashTable = [];
    for (i = 0; i < fileHashCount; i++) fileHashTable.push(0xFFFFFFFF);
    var dirHashTable = [];
    for (i = 0; i < dirHashCount; i++) dirHashTable.push(0xFFFFFFFF);

    for (i = 0; i < entries.length; i++) {
      var e = entries[i];
      var o = fileTableOfs + e.entryOffset;
      writeU32(img, o, 0); // parent (racine)
      writeU32(img, o + 4, i + 1 < n ? entries[i + 1].entryOffset : 0xFFFFFFFF); // sibling
      writeU64(img, o + 8, e.dataOffset);
      writeU64(img, o + 16, e.data.length);
      var h = calcPathHash(0, e.nameBytes);
      var slot = h % fileHashCount;
      writeU32(img, o + 24, fileHashTable[slot]);
      fileHashTable[slot] = e.entryOffset;
      writeU32(img, o + 28, e.nameLen);
      img.set(e.nameBytes, o + 0x20);
    }

    // Entrée du dossier racine
    var root = dirTableOfs;
    writeU32(img, root, 0);
    writeU32(img, root + 4, 0xFFFFFFFF);
    writeU32(img, root + 8, 0xFFFFFFFF);
    writeU32(img, root + 12, n ? entries[0].entryOffset : 0xFFFFFFFF);
    var rootHash = calcPathHash(0, new Uint8Array(0));
    var rootSlot = rootHash % dirHashCount;
    writeU32(img, root + 16, dirHashTable[rootSlot]);
    dirHashTable[rootSlot] = 0;
    writeU32(img, root + 20, 0);

    for (i = 0; i < dirHashCount; i++) writeU32(img, dirHashTableOfs + i * 4, dirHashTable[i]);
    for (i = 0; i < fileHashCount; i++) writeU32(img, fileHashTableOfs + i * 4, fileHashTable[i]);

    return { image: img, size: totalSize };
  }

  // ---------------------------------------------------------------------------
  // IVFC et sections NCA
  // ---------------------------------------------------------------------------

  var IVFC_BLOCK_SIZE = 0x4000;

  async function ivfcCreateLevel(src) {
    var hashes = [];
    for (var off = 0; off < src.length; off += IVFC_BLOCK_SIZE) {
      hashes.push(await sha256(src.subarray(off, Math.min(off + IVFC_BLOCK_SIZE, src.length))));
    }
    var rawLen = hashes.length * 0x20;
    var padLen = IVFC_BLOCK_SIZE - (rawLen % IVFC_BLOCK_SIZE); // toujours entre 1 et 0x4000
    var out = new Uint8Array(rawLen + padLen);
    for (var i = 0; i < hashes.length; i++) out.set(hashes[i], i * 0x20);
    return out;
  }

  function makeFsHeaderRomfs(sizes, masterHash) {
    var h = new Uint8Array(0x200);
    writeU16(h, 0, 2); // version
    h[2] = 0; // FS_TYPE_ROMFS
    h[3] = 3; // HASH_TYPE_ROMFS
    h[4] = 3; // CRYPT_CTR

    writeU32(h, 8, 0x43465649); // "IVFC"
    writeU32(h, 12, 0x20000);
    writeU32(h, 16, 0x20);
    writeU32(h, 20, 7);

    var logical = 0;
    for (var i = 0; i < 6; i++) {
      var o = 24 + i * 0x18;
      writeU64(h, o, logical);
      writeU64(h, o + 8, sizes[i]);
      writeU32(h, o + 16, 0x0E); // log2(0x4000)
      writeU32(h, o + 20, 0);
      logical += sizes[i];
    }
    h.set(masterHash, 8 + 0xC0);
    return h;
  }

  function makeFsHeaderPfs0(blockSize, masterHash, hashTableSize, pfs0Offset, pfs0Size) {
    var h = new Uint8Array(0x200);
    writeU16(h, 0, 2);
    h[2] = 1; // FS_TYPE_PFS0
    h[3] = 2; // HASH_TYPE_PFS0
    h[4] = 3; // CRYPT_CTR

    h.set(masterHash, 8);
    writeU32(h, 8 + 0x20, blockSize);
    writeU32(h, 8 + 0x24, 2);
    writeU64(h, 8 + 0x28, 0);
    writeU64(h, 8 + 0x30, hashTableSize);
    writeU64(h, 8 + 0x38, pfs0Offset);
    writeU64(h, 8 + 0x40, pfs0Size);
    return h;
  }

  async function buildPfs0Section(files, blockSize) {
    var pfs0 = buildPfs0(files);
    var blockCount = Math.max(1, Math.ceil(pfs0.length / blockSize));
    var hashTable = new Uint8Array(blockCount * 0x20);
    for (var i = 0; i < blockCount; i++) {
      var start = i * blockSize;
      var end = Math.min(start + blockSize, pfs0.length);
      hashTable.set(await sha256(pfs0.subarray(start, end)), i * 0x20);
    }
    var masterHash = await sha256(hashTable);
    var hashTableSize = hashTable.length;
    var padLen = 0x200 - (hashTableSize % 0x200); // toujours entre 0x20 et 0x200
    var pfs0Offset = hashTableSize + padLen;

    var raw = concatBytes(hashTable, new Uint8Array(padLen), pfs0);
    var extra = (0x200 - (raw.length % 0x200)) % 0x200;
    var data = extra ? concatBytes(raw, new Uint8Array(extra)) : raw;

    var fsHeader = makeFsHeaderPfs0(blockSize, masterHash, hashTableSize, pfs0Offset, pfs0.length);
    return { data: data, fsHeader: fsHeader };
  }

  async function buildRomfsSection(files) {
    var romfs = buildRomFs(files);
    var image = romfs.image;

    var lvl6Pad = IVFC_BLOCK_SIZE - (image.length % IVFC_BLOCK_SIZE); // toujours entre 1 et 0x4000
    var lvl6 = new Uint8Array(image.length + lvl6Pad);
    lvl6.set(image, 0);

    var levels = new Array(6);
    var sizes = new Array(6);
    levels[5] = lvl6;
    sizes[5] = image.length; // taille RomFS sans le bourrage (comme hacBrewPack)

    for (var b = 4; b >= 0; b--) {
      levels[b] = await ivfcCreateLevel(levels[b + 1]);
      sizes[b] = levels[b].length;
    }

    var masterHash = await sha256(levels[0]);
    var fsHeader = makeFsHeaderRomfs(sizes, masterHash);
    var data = concatBytes(levels[0], levels[1], levels[2], levels[3], levels[4], levels[5]);
    return { data: data, fsHeader: fsHeader };
  }

  // ---------------------------------------------------------------------------
  // NACP et CNMT
  // ---------------------------------------------------------------------------

  function buildNacp(titleName, publisher, titleId) {
    var nacp = new Uint8Array(0x4000);
    var nameBytes = encoder.encode(titleName).slice(0, 0x1FF);
    var pubBytes = encoder.encode(publisher).slice(0, 0xFF);

    for (var i = 0; i < 12; i++) {
      nacp.set(nameBytes, i * 0x300);
      nacp.set(pubBytes, i * 0x300 + 0x200);
    }

    nacp[0x3025] = 1; // StartupUserAccount
    writeU32(nacp, 0x302C, 0x00000BFF); // SupportedLanguageFlag
    nacp[0x3036] = 1; // DataLossConfirmation
    writeU64(nacp, 0x3038, titleId); // PresenceGroupId

    var rating = [0x0C, 0xFF, 0xFF, 0x0A, 0xFF, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0D, 0x0D];
    for (i = 0; i < 0x20; i++) nacp[0x3040 + i] = i < rating.length ? rating[i] : 0xFF;

    nacp.set(encoder.encode('1.0.0'), 0x3060); // DisplayVersion
    writeU64(nacp, 0x3070, titleId + 0x1000n); // AddOnContentBaseId
    writeU64(nacp, 0x3078, titleId); // SaveDataOwnerId
    writeU64(nacp, 0x3080, 0x03E00000n); // UserAccountSaveDataSize
    writeU64(nacp, 0x3088, 0x00180000n); // UserAccountSaveDataJournalSize
    for (i = 0; i < 8; i++) writeU64(nacp, 0x30B0 + i * 8, titleId); // LocalCommunicationId
    nacp[0x30F0] = 2; // LogoType
    nacp[0x30F1] = 0; // LogoHandling : auto
    return nacp;
  }

  function writeContentRecord(buf, off, hash, size, type) {
    buf.set(hash, off);
    buf.set(hash.subarray(0, 0x10), off + 0x20);
    var s = BigInt(size);
    for (var i = 0; i < 6; i++) {
      buf[off + 0x30 + i] = Number(s & 0xFFn);
      s >>= 8n;
    }
    buf[off + 0x36] = type;
    buf[off + 0x37] = 0;
  }

  function buildCnmt(titleId, programHash, programSize, controlHash, controlSize) {
    var out = new Uint8Array(0xC0);
    // En-tête CNMT (0x20 octets)
    writeU64(out, 0, titleId);
    writeU32(out, 8, 0); // title_version
    out[0x0C] = 0x80; // Application
    out[0x0D] = 0;
    writeU16(out, 0x0E, 0x10); // extended_header_size
    writeU16(out, 0x10, 2); // content_entry_count
    writeU16(out, 0x12, 0); // meta_entry_count
    // En-tête étendu (0x10 octets) à 0x20
    writeU64(out, 0x20, titleId + 0x800n); // patch_title_id
    writeU32(out, 0x28, 0); // required_system_version
    writeU32(out, 0x2C, 0);
    // Enregistrements de contenu à 0x30
    writeContentRecord(out, 0x30, programHash, programSize, 1); // Program
    writeContentRecord(out, 0x68, controlHash, controlSize, 3); // Control
    // Digest (0x20 octets) à 0xA0 : laissé à zéro
    return out;
  }

  // ---------------------------------------------------------------------------
  // NPDM (chargeur) : title ID, plage de title ID, modulus ACID
  // ---------------------------------------------------------------------------

  function patchNpdm(npdmBytes, titleId, modulus) {
    var npdm = new Uint8Array(npdmBytes);
    var dv = new DataView(npdm.buffer);
    if (npdm.length < 0x80 || dv.getUint32(0, true) !== 0x4154454D) {
      fail('NPDM du chargeur invalide.');
    }
    var aci0Offset = dv.getUint32(0x70, true);
    var acidOffset = dv.getUint32(0x78, true);
    if (aci0Offset + 0x18 > npdm.length || acidOffset + 0x240 > npdm.length) {
      fail('NPDM du chargeur tronqué.');
    }
    if (dv.getUint32(aci0Offset, true) !== 0x30494341) fail('NPDM : en-tête ACI0 invalide.');
    if (dv.getUint32(acidOffset + 0x200, true) !== 0x44494341) fail('NPDM : en-tête ACID invalide.');

    writeU64(npdm, aci0Offset + 0x10, titleId);
    writeU64(npdm, acidOffset + 0x210, titleId); // title_id_range_min
    writeU64(npdm, acidOffset + 0x218, titleId); // title_id_range_max
    if (modulus) npdm.set(modulus, acidOffset + 0x100);
    return npdm;
  }

  // ---------------------------------------------------------------------------
  // NCA
  // ---------------------------------------------------------------------------

  function sectionCounter(fsHeader, startByteOffset) {
    var ctr = new Uint8Array(16);
    var base = fsHeader.subarray(0x140, 0x148);
    for (var j = 0; j < 8; j++) ctr[j] = base[8 - j - 1];
    var value = BigInt(startByteOffset) >> 4n;
    for (var i = 0; i < 8; i++) {
      ctr[15 - i] = Number(value & 0xFFn);
      value >>= 8n;
    }
    return ctr;
  }

  async function assembleNca(params) {
    // params : { contentType, titleId, keys, sections: [{data, fsHeader}], keyAreaKey, sign, rsa }
    var sections = params.sections;
    var i;
    var totalSize = 0xC00;
    var entries = [];
    var sectionHashes = [];
    for (i = 0; i < sections.length; i++) {
      var startSector = totalSize / 0x200;
      totalSize += sections[i].data.length;
      var endSector = totalSize / 0x200;
      entries.push({ start: startSector, end: endSector });
      sectionHashes.push(await sha256(sections[i].fsHeader));
    }

    var header = new Uint8Array(0xC00);
    var dv = new DataView(header.buffer);
    dv.setUint32(0x200, 0x3341434E, true); // "NCA3"
    header[0x204] = 0; // distribution
    header[0x205] = params.contentType;
    header[0x206] = 0; // crypto_type (keygeneration 1)
    header[0x207] = 0; // kaek_ind
    writeU64(header, 0x208, BigInt(totalSize));
    writeU64(header, 0x210, params.titleId);
    writeU32(header, 0x21C, SDK_VERSION);
    header[0x220] = 0; // crypto_type2

    for (i = 0; i < sections.length; i++) {
      var eo = 0x240 + i * 0x10;
      writeU32(header, eo, entries[i].start);
      writeU32(header, eo + 4, entries[i].end);
      header[eo + 8] = 1;
      header.set(sectionHashes[i], 0x280 + i * 0x20);
      header.set(sections[i].fsHeader, 0x400 + i * 0x200);
    }

    // Zone de clés : l'emplacement 2 contient la clé de section, chiffrée en AES-ECB.
    var keyArea = new Uint8Array(0x40);
    keyArea.set(params.keyAreaKey, 0x20);
    var encryptedKeyArea = await aesEcbEncrypt(params.keys.keyAreaKey, keyArea);
    header.set(encryptedKeyArea, 0x300);

    // Signature PSS de l'en-tête (programme uniquement).
    var signed = false;
    if (params.sign && params.rsa && params.rsa.pkcs8) {
      try {
        var sig = await rsaPssSign(params.rsa.pkcs8, header.subarray(0x200, 0x400));
        if (sig && sig.length === 0x100) {
          header.set(sig, 0x100);
          signed = true;
        }
      } catch (e) {
        signed = false;
      }
    }

    // Chiffrement de l'en-tête (AES-XTS, 6 secteurs de 0x200 octets).
    var encryptedHeader = await aesXtsEncrypt(params.keys.headerKey, header, 0, 0x200);

    var out = new Uint8Array(totalSize);
    out.set(encryptedHeader, 0);

    // Chiffrement des sections (AES-CTR).
    var offset = 0xC00;
    for (i = 0; i < sections.length; i++) {
      var counter = sectionCounter(sections[i].fsHeader, offset);
      var enc = await aesCtrCrypt(params.keyAreaKey, counter, sections[i].data);
      out.set(enc, offset);
      offset += sections[i].data.length;
    }

    return { bytes: out, signed: signed };
  }

  // ---------------------------------------------------------------------------
  // Conversion NRO -> NSP
  // ---------------------------------------------------------------------------

  function cleanTitleName(nroName) {
    var s = String(nroName || '')
      .replace(/^.*[\\/]/, '')
      .replace(/\.nro$/i, '')
      .replace(/[\u0000-\u001f\u007f]/g, ' ')
      .trim();
    if (!s) s = 'Homebrew';
    var bytes = encoder.encode(s);
    if (bytes.length > 511) {
      var end = 511;
      while (end > 0 && (bytes[end] & 0xC0) === 0x80) end--;
      s = decoder.decode(bytes.subarray(0, end));
    }
    return s;
  }

  function safeFileName(name) {
    var s = String(name).replace(/[\\/:*?"<>|\u0000-\u001f\u007f]/g, '_').replace(/[. ]+$/g, '').trim();
    if (!s) s = 'homebrew';
    return s;
  }

  function isValidNro(bytes) {
    return bytes && bytes.length >= 0x14 &&
      bytes[0x10] === 0x4E && bytes[0x11] === 0x52 &&
      bytes[0x12] === 0x4F && bytes[0x13] === 0x30; // "NRO0" à l'offset 0x10
  }

  async function convertNroToNsp(opts) {
    opts = opts || {};
    var report = typeof opts.onProgress === 'function' ? opts.onProgress : function () {};

    requireCrypto();
    if (!opts.nro || !opts.nro.length) fail('Le fichier NRO est vide.');
    if (!isValidNro(opts.nro)) fail('Ce fichier n\'est pas un NRO valide (en-tête « NRO0 » introuvable).');
    if (!opts.keys || !opts.keys.headerKey || opts.keys.headerKey.length !== 32 ||
        !opts.keys.keyAreaKey || opts.keys.keyAreaKey.length !== 16) {
      fail('Clés manquantes : header_key et key_area_key_application_00 sont nécessaires.');
    }
    if (!opts.loaderNso || !opts.loaderNpdm || !opts.icon) {
      fail('Ressources du convertisseur non chargées.');
    }

    var keys = opts.keys;
    var nro = opts.nro;
    var nroName = opts.nroName || 'homebrew.nro';

    report(3, 'Analyse du NRO');
    var titleName = cleanTitleName(nroName);
    var nroDigest = await sha256(nro);
    var titleIdHex = '05' + bytesToHex(nroDigest.subarray(0, 5)) + '0000';
    var titleId = BigInt('0x' + titleIdHex);

    // Clé RSA (modulus ACID + signature PSS du programme). Si indisponible, le NSP reste utilisable avec sigpatches.
    var sign = !opts.noSign;
    var rsa = getRsaMaterial();
    var modulus = (sign && rsa && rsa.modulus) ? rsa.modulus : null;
    var npdm = patchNpdm(opts.loaderNpdm, titleId, modulus);
    var nacp = buildNacp(titleName, PUBLISHER, titleId);

    var keyAreaKeys = opts.keyAreaKeys || [randomBytes(16), randomBytes(16), randomBytes(16)];

    // --- NCA Programme : ExeFS (chargeur + main.npdm) + RomFS (app.nro) ---
    report(8, 'Construction de l\'ExeFS et du RomFS');
    var exefs = await buildPfs0Section([
      { name: 'main', data: opts.loaderNso },
      { name: 'main.npdm', data: npdm }
    ], 0x10000);
    var programRomfs = await buildRomfsSection([{ name: 'app.nro', data: nro }]);

    report(18, 'Chiffrement de la NCA Programme');
    var programResult = await assembleNca({
      contentType: 0,
      titleId: titleId,
      keys: keys,
      sections: [exefs, programRomfs],
      keyAreaKey: keyAreaKeys[0],
      sign: sign,
      rsa: sign ? rsa : null
    });
    var programNca = programResult.bytes;

    // --- NCA Control : RomFS (control.nacp + icône) ---
    report(55, 'Construction de la NCA Control');
    var controlRomfs = await buildRomfsSection([
      { name: 'control.nacp', data: nacp },
      { name: 'icon_AmericanEnglish.dat', data: opts.icon }
    ]);
    var controlResult = await assembleNca({
      contentType: 2,
      titleId: titleId,
      keys: keys,
      sections: [controlRomfs],
      keyAreaKey: keyAreaKeys[1],
      sign: false,
      rsa: null
    });
    var controlNca = controlResult.bytes;

    // --- NCA Meta : CNMT ---
    report(75, 'Construction de la NCA Meta');
    var programHash = await sha256(programNca);
    var controlHash = await sha256(controlNca);
    var cnmt = buildCnmt(titleId, programHash, programNca.length, controlHash, controlNca.length);
    var metaPfs = await buildPfs0Section([
      { name: 'Application_' + titleIdHex + '.cnmt', data: cnmt }
    ], 0x1000);
    var metaResult = await assembleNca({
      contentType: 1,
      titleId: titleId,
      keys: keys,
      sections: [metaPfs],
      keyAreaKey: keyAreaKeys[2],
      sign: false,
      rsa: null
    });
    var metaNca = metaResult.bytes;
    var metaHash = await sha256(metaNca);

    // --- NSP : PFS0 avec les 3 NCA ---
    report(92, 'Assemblage du fichier NSP');
    var nsp = buildPfs0([
      { name: bytesToHex(programHash.subarray(0, 16)) + '.nca', data: programNca },
      { name: bytesToHex(controlHash.subarray(0, 16)) + '.nca', data: controlNca },
      { name: bytesToHex(metaHash.subarray(0, 16)) + '.cnmt.nca', data: metaNca }
    ]);

    report(100, 'Terminé');
    return {
      nsp: nsp,
      titleId: titleIdHex,
      titleName: titleName,
      fileName: safeFileName(titleName) + '.nsp',
      signed: programResult.signed
    };
  }

  var api = {
    version: '1.0.0',
    parseProdKeys: parseProdKeys,
    convertNroToNsp: convertNroToNsp,
    isValidNro: isValidNro,
    _internals: {
      buildNacp: buildNacp,
      buildRomFs: buildRomFs,
      buildPfs0: buildPfs0,
      patchNpdm: patchNpdm,
      getRsaMaterial: getRsaMaterial,
      cleanTitleName: cleanTitleName
    }
  };

  global.NspConverter = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
