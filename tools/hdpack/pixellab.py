#!/usr/bin/env python3
"""Minimal client for PixelLab's MCP server (https://api.pixellab.ai/mcp).

    pixellab.py --list                  list the server's tools (free)
    pixellab.py <tool> '<json args>'    call one tool, print its text result

As a module: Client().call(tool, args) -> (text, is_error).

The API token is taken from $PIXELLAB_TOKEN, else from the Authorization
header of the "pixellab" MCP server in the Claude Code user config
(~/.claude.json, mcpServers.pixellab.headers, at any depth). It is sent only
to the PixelLab MCP endpoint and never printed or written anywhere.

Careful: tools such as create_character and animate_character spend your
PixelLab generations. get_character, list_characters and tools/list are free.
"""
import json
import os
import sys
import urllib.error
import urllib.request

URL = 'https://api.pixellab.ai/mcp'
CLAUDE_CONFIG = os.path.join(os.path.expanduser('~'), '.claude.json')


class PixelLabError(Exception):
    pass


def _find_server(node):
    if isinstance(node, dict):
        servers = node.get('mcpServers')
        if isinstance(servers, dict) and isinstance(
                servers.get('pixellab'), dict):
            return servers['pixellab']
        for v in node.values():
            s = _find_server(v)
            if s:
                return s
    elif isinstance(node, list):
        for v in node:
            s = _find_server(v)
            if s:
                return s
    return None


def auth():
    """(url, headers) for the server; raises PixelLabError without a token"""
    token = os.environ.get('PIXELLAB_TOKEN')
    if token:
        return URL, {'Authorization': 'Bearer ' + token.strip()}
    try:
        with open(CLAUDE_CONFIG) as f:
            server = _find_server(json.load(f))
    except (OSError, ValueError):
        server = None
    headers = (server or {}).get('headers') or {}
    if not any(k.lower() == 'authorization' for k in headers):
        raise PixelLabError(
            'no PixelLab token: set PIXELLAB_TOKEN or add the pixellab MCP '
            'server to Claude Code (claude mcp add ... --header '
            '"Authorization: Bearer <token>")')
    url = server.get('url') or URL
    if not url.startswith('https://api.pixellab.ai/'):
        url = URL       # never send the token anywhere else
    return url, dict(headers)


class Client:
    def __init__(self, timeout=120):
        self.url, self.headers = auth()
        self.timeout = timeout
        self.session = None
        self.next_id = 1
        self.rpc('initialize', {
            'protocolVersion': '2025-03-26', 'capabilities': {},
            'clientInfo': {'name': 'lotr-hdpack', 'version': '1'}})
        self.rpc('notifications/initialized', notify=True)

    def rpc(self, method, params=None, notify=False):
        body = {'jsonrpc': '2.0', 'method': method}
        if params is not None:
            body['params'] = params
        rid = None
        if not notify:
            rid = self.next_id
            self.next_id += 1
            body['id'] = rid
        h = dict(self.headers)
        h['Content-Type'] = 'application/json'
        h['Accept'] = 'application/json, text/event-stream'
        if self.session:
            h['Mcp-Session-Id'] = self.session
        req = urllib.request.Request(self.url, json.dumps(body).encode(), h)
        try:
            resp = urllib.request.urlopen(req, timeout=self.timeout)
        except urllib.error.HTTPError as e:
            raise PixelLabError('HTTP %d: %s' % (
                e.code, e.read().decode('utf-8', 'replace')[:500]))
        except urllib.error.URLError as e:
            raise PixelLabError('cannot reach %s: %s' % (self.url, e.reason))
        self.session = resp.headers.get('Mcp-Session-Id') or self.session
        text = resp.read().decode('utf-8', 'replace')
        if notify or not text.strip():
            return None
        if 'text/event-stream' in (resp.headers.get('Content-Type') or ''):
            out = None
            for line in text.splitlines():
                if line.startswith('data:'):
                    msg = json.loads(line[5:].strip())
                    if msg.get('id') == rid:
                        out = msg
            if out is None:
                raise PixelLabError('no reply to %s in the event stream'
                                    % method)
            return out
        return json.loads(text)

    def list_tools(self):
        r = self.rpc('tools/list', {})
        if 'error' in r:
            raise PixelLabError(json.dumps(r['error'])[:2000])
        return r['result']['tools']

    def call(self, tool, args):
        """call a tool; returns (text of the result, is_error)"""
        r = self.rpc('tools/call', {'name': tool, 'arguments': args})
        if 'error' in r:
            return 'error: ' + json.dumps(r['error'])[:2000], True
        res = r.get('result', {})
        parts = []
        for c in res.get('content', []):
            if c.get('type') == 'text':
                parts.append(c['text'])
            else:
                parts.append('[%s content, %d bytes]'
                             % (c.get('type'), len(json.dumps(c))))
        return '\n'.join(parts), bool(res.get('isError'))


def main():
    if len(sys.argv) == 2 and sys.argv[1] == '--list':
        tools = Client().list_tools()
        for t in tools:
            print(t['name'])
        return
    if len(sys.argv) != 3 or sys.argv[1].startswith('-'):
        sys.exit(__doc__.strip())
    try:
        args = json.loads(sys.argv[2])
    except ValueError as e:
        sys.exit('bad JSON arguments: %s' % e)
    text, err = Client().call(sys.argv[1], args)
    print(text)
    if err:
        sys.exit(1)


if __name__ == '__main__':
    try:
        main()
    except PixelLabError as e:
        sys.exit('pixellab: %s' % e)
