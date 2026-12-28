"""
Smolix MicroPython `requests` module.

A lightweight, requests-style HTTP/HTTPS client backed by the Smolix kernel
TCP/TLS stack.  Supports get/post/put/patch/delete/head/options, query
parameters, JSON/form request bodies, response headers, status codes and
.json() decoding.  HTTPS works through the kernel TLS client.
"""
import json as _json
import smolix as _smolix

__version__ = "0.1"


class RequestException(OSError):
    pass


class HTTPError(RequestException):
    pass


class ConnectionError(RequestException):
    pass


class Timeout(RequestException):
    pass


class CaseInsensitiveDict:
    def __init__(self, data=None):
        self._d = {}
        self._k = {}
        if data:
            if hasattr(data, "items"):
                items = data.items()
            else:
                items = data
            for k, v in items:
                self[k] = v

    def __setitem__(self, key, value):
        lk = key.lower() if isinstance(key, str) else key
        self._d[lk] = value
        self._k[lk] = key

    def __getitem__(self, key):
        lk = key.lower() if isinstance(key, str) else key
        return self._d[lk]

    def __delitem__(self, key):
        lk = key.lower() if isinstance(key, str) else key
        del self._d[lk]
        del self._k[lk]

    def __contains__(self, key):
        lk = key.lower() if isinstance(key, str) else key
        return lk in self._d

    def get(self, key, default=None):
        lk = key.lower() if isinstance(key, str) else key
        return self._d.get(lk, default)

    def update(self, other=None, **kwargs):
        if other:
            if isinstance(other, dict):
                for k in other:
                    self[k] = other[k]
            else:
                for k, v in other:
                    self[k] = v
        for k in kwargs:
            self[k] = kwargs[k]

    def keys(self):
        return [self._k[k] for k in self._d]

    def values(self):
        return [self._d[k] for k in self._d]

    def items(self):
        return [(self._k[k], self._d[k]) for k in self._d]

    def __iter__(self):
        return iter(self.keys())

    def __len__(self):
        return len(self._d)

    def copy(self):
        return CaseInsensitiveDict(self.items())

    def __repr__(self):
        return repr(dict(self.items()))


_REASONS = {
    200: "OK", 201: "Created", 202: "Accepted", 204: "No Content",
    206: "Partial Content", 301: "Moved Permanently", 302: "Found",
    303: "See Other", 304: "Not Modified", 307: "Temporary Redirect",
    308: "Permanent Redirect", 400: "Bad Request", 401: "Unauthorized",
    403: "Forbidden", 404: "Not Found", 405: "Method Not Allowed",
    409: "Conflict", 413: "Payload Too Large", 429: "Too Many Requests",
    500: "Internal Server Error", 501: "Not Implemented", 502: "Bad Gateway",
    503: "Service Unavailable", 504: "Gateway Timeout",
}


def _parse_headers(raw):
    out = []
    if not raw:
        return out
    lines = raw.split("\n")
    for i in range(1, len(lines)):
        line = lines[i]
        if line.endswith("\r"):
            line = line[:-1]
        if not line:
            break
        if ":" in line:
            k, v = line.split(":", 1)
            out.append((k.strip(), v.strip()))
    return out


class _RawResponse:
    def __init__(self, content):
        self._data = content
        self._pos = 0
        self.closed = False

    def readinto(self, buf):
        if self._pos >= len(self._data):
            return 0
        n = len(buf)
        rem = len(self._data) - self._pos
        if n > rem:
            n = rem
        buf[:n] = self._data[self._pos : self._pos + n]
        self._pos += n
        return n

    def read(self, size=-1):
        if self._pos >= len(self._data):
            return b""
        if size is None or size < 0:
            size = len(self._data) - self._pos
        end = self._pos + size
        if end > len(self._data):
            end = len(self._data)
        out = self._data[self._pos:end]
        self._pos = end
        return out

    def close(self):
        self.closed = True


class Response:
    def __init__(self, method, url, status_code, content, raw_headers):
        self.method = method
        self.url = url
        self.status_code = status_code
        self.content = content
        self.raw = _RawResponse(content)
        self.headers = CaseInsensitiveDict(_parse_headers(raw_headers))
        self.reason = _REASONS.get(status_code, "")
        self.encoding = "utf-8"
        self.history = []
        self.ok = status_code < 400
        self._text = None

    @property
    def text(self):
        if self._text is None:
            try:
                self._text = self.content.decode(self.encoding, "replace")
            except Exception:
                self._text = str(self.content)
        return self._text

    def json(self, **kwargs):
        return _json.loads(self.text)

    def raise_for_status(self):
        if 400 <= self.status_code < 600:
            raise HTTPError("%d %s for url: %s" % (self.status_code, self.reason, self.url))

    def iter_content(self, chunk_size=1, decode_unicode=False):
        if chunk_size is None:
            chunk_size = len(self.content) or 1
        for i in range(0, len(self.content), chunk_size):
            chunk = self.content[i:i + chunk_size]
            if decode_unicode:
                chunk = chunk.decode(self.encoding, "replace")
            yield chunk

    def iter_lines(self, chunk_size=512, decode_unicode=False):
        data = self.text if decode_unicode else self.content
        sep = "\n" if decode_unicode else b"\n"
        for line in data.split(sep):
            if decode_unicode and line.endswith("\r"):
                line = line[:-1]
            elif not decode_unicode and line.endswith(b"\r"):
                line = line[:-1]
            yield line

    def close(self):
        self.raw.close()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


_SAFE = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.~"


def _is_unreserved(b):
    return ((48 <= b <= 57) or (65 <= b <= 90) or (97 <= b <= 122) or
            b == 45 or b == 46 or b == 95 or b == 126)


def _quote(value):
    if isinstance(value, str):
        data = value.encode()
    else:
        data = value
    out = []
    for b in data:
        if _is_unreserved(b):
            out.append(chr(b))
        else:
            out.append("%%%02X" % b)
    return "".join(out)


def _str(value):
    if isinstance(value, str):
        return value
    if isinstance(value, bytes):
        return value.decode()
    return str(value)


def _encode_params(data):
    parts = []
    if isinstance(data, dict):
        items = data.items()
    else:
        items = data
    for k, v in items:
        if isinstance(v, (list, tuple)):
            for vv in v:
                parts.append(_quote(_str(k)) + "=" + _quote(_str(vv)))
        else:
            parts.append(_quote(_str(k)) + "=" + _quote(_str(v)))
    return "&".join(parts)


def request(method, url, params=None, data=None, headers=None, json=None,
            cookies=None, files=None, auth=None, timeout=None,
            allow_redirects=True, proxies=None, hooks=None, stream=None,
            verify=None, cert=None, **kwargs):
    if params:
        qs = _encode_params(params)
        if qs:
            url = url + ("&" if "?" in url else "?") + qs
    content_type = None
    hdr_lines = ""
    if headers:
        if hasattr(headers, "items"):
            hitems = headers.items()
        else:
            hitems = headers
        for k, v in hitems:
            lk = k.lower()
            if lk == "content-type":
                content_type = v
            elif lk in ("host", "content-length", "connection"):
                continue
            else:
                hdr_lines = hdr_lines + "%s: %s\r\n" % (k, v)
    if json is not None:
        data = _json.dumps(json)
        if content_type is None:
            content_type = "application/json"
    if data is not None:
        if isinstance(data, dict) or isinstance(data, list):
            data = _encode_params(data).encode()
            if content_type is None:
                content_type = "application/x-www-form-urlencoded"
        elif isinstance(data, str):
            data = data.encode()
        elif isinstance(data, bytearray):
            data = bytes(data)
    else:
        data = b""
    method = method.upper()
    try:
        status, content, raw_headers = _smolix.http_request(
            method, url, data, content_type, hdr_lines if hdr_lines else None)
    except OSError as e:
        err = e.args[0] if e.args else 0
        if err in (11, 110, 4):
            raise Timeout(str(e))
        raise ConnectionError(str(e))
    return Response(method, url, status, content, raw_headers)


def get(url, params=None, **kwargs):
    return request("GET", url, params=params, **kwargs)


def post(url, data=None, json=None, **kwargs):
    return request("POST", url, data=data, json=json, **kwargs)


def put(url, data=None, **kwargs):
    return request("PUT", url, data=data, **kwargs)


def patch(url, data=None, **kwargs):
    return request("PATCH", url, data=data, **kwargs)


def delete(url, **kwargs):
    return request("DELETE", url, **kwargs)


def head(url, **kwargs):
    return request("HEAD", url, **kwargs)


def options(url, **kwargs):
    return request("OPTIONS", url, **kwargs)


class Session:
    def __init__(self):
        self.headers = CaseInsensitiveDict()
        self.params = {}
        self.auth = None
        self.cookies = {}

    def request(self, method, url, **kwargs):
        headers = CaseInsensitiveDict(self.headers)
        h = kwargs.get("headers")
        if h:
            headers.update(h)
        kwargs["headers"] = headers
        if self.params:
            merged = dict(self.params)
            p = kwargs.get("params")
            if p:
                if isinstance(p, dict):
                    merged.update(p)
                else:
                    merged = list(merged.items()) + list(p)
            kwargs["params"] = merged
        return request(method, url, **kwargs)

    def get(self, url, **kwargs):
        return self.request("GET", url, **kwargs)

    def post(self, url, data=None, json=None, **kwargs):
        return self.request("POST", url, data=data, json=json, **kwargs)

    def put(self, url, data=None, **kwargs):
        return self.request("PUT", url, data=data, **kwargs)

    def patch(self, url, data=None, **kwargs):
        return self.request("PATCH", url, data=data, **kwargs)

    def delete(self, url, **kwargs):
        return self.request("DELETE", url, **kwargs)

    def head(self, url, **kwargs):
        return self.request("HEAD", url, **kwargs)

    def options(self, url, **kwargs):
        return self.request("OPTIONS", url, **kwargs)

    def close(self):
        pass

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


def session():
    return Session()
