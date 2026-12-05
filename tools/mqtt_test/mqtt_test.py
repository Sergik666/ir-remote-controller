"""Exercise the controller MQTT protocol using unique request IDs."""
import argparse
import asyncio
import json
import os
import ssl
import statistics
import time
import uuid
from pathlib import Path

import aiomqtt
from dotenv import load_dotenv

import sys

# aiomqtt requires SelectorEventLoop on Windows.
if sys.platform == "win32":
    asyncio.set_event_loop_policy(
        asyncio.WindowsSelectorEventLoopPolicy()
    )

async def run(args):
    load_dotenv(Path(__file__).with_name('.env'))
    prefix = 'ir/devices/' + os.environ['MQTT_DEVICE_ID']
    pending = {}
    results = []
    late = []
    publish_slots = asyncio.Semaphore(args.max_inflight)
    async with aiomqtt.Client(os.environ['MQTT_HOST'], port=int(os.getenv('MQTT_PORT', '8883')), username=os.environ['MQTT_USERNAME'], password=os.environ['MQTT_PASSWORD'], tls_context=ssl.create_default_context(), identifier='ir-test-' + uuid.uuid4().hex[:16], timeout=args.publish_timeout) as client:
        await client.subscribe(prefix + '/response', qos=1)

        async def receive():
            async for msg in client.messages:
                try:
                    data = json.loads(msg.payload)
                    future = pending.get(data.get('request_id'))
                    if future is not None and not future.done():
                        future.set_result((data, time.monotonic()))
                    else:
                        late.append(data)
                        print(json.dumps(dict(event='unmatched_or_late_response', response=data)), flush=True)
                except (ValueError, AttributeError, TypeError):
                    continue

        async def request(label, payload, expected):
            rid = payload['request_id']
            future = asyncio.get_running_loop().create_future()
            pending[rid] = future
            start = time.monotonic()
            stage = 'publish'
            publish_ms = None
            try:
                async with publish_slots:
                    publish_start = time.monotonic()
                    await client.publish(prefix + '/command', json.dumps(payload), qos=1, retain=False, timeout=args.publish_timeout)
                    publish_ms = round((time.monotonic()-publish_start)*1000, 1)
                stage = 'response'
                data, end = await asyncio.wait_for(asyncio.shield(future), args.timeout)
                ok = all(data.get(k) == v for k, v in expected.items())
                if label == 'overflow' and data.get('success') is False and data.get('action') == 'error' and data.get('error') == 'queue_full':
                    ok = True
                result = dict(test=label, request_id=rid, ok=ok, ms=round((end-start)*1000, 1), publish_ms=publish_ms, response=data)
            except (TimeoutError, aiomqtt.MqttError) as exc:
                is_timeout = isinstance(exc, TimeoutError) or 'timed out' in str(exc).lower() or 'timeout' in str(exc).lower()
                result = dict(test=label, request_id=rid, ok=False, error=stage + ('_timeout' if is_timeout else '_error'), exception_type=type(exc).__name__, detail=str(exc), elapsed_ms=round((time.monotonic()-start)*1000, 1), publish_ms=publish_ms)
                if future.done() and not future.cancelled():
                    result['observed_response'] = future.result()[0]
            finally:
                pending.pop(rid, None)
                if not future.done():
                    future.cancel()
            results.append(result)
            print(json.dumps(result), flush=True)
            return result

        def ir(rid=None, code='FF5AA5', **extra):
            return dict(request_id=rid or uuid.uuid4().hex, action='send_ir', protocol='NEC', code=code, bits=32) | extra

        async def ping(label):
            return await request(label, dict(request_id=uuid.uuid4().hex, action='ping'), dict(success=True, action='pong'))

        reader = asyncio.create_task(receive())
        try:
            before = await ping('ping_before')
            if before['ok'] and args.mode == 'functional':
                good = dict(success=True, action='send_ir', duplicate=False)
                for i in range(3):
                    await request('sequential', ir(code='FF5AA5' if i%2==0 else 'FF10EF'), good)
                base = uuid.uuid4().hex
                for i in (3, 2, 1):
                    await request('reverse_ids', ir(base+'-'+str(i)), good)
                p = ir()
                first = await request('duplicate_original', p, good)
                if first['ok']:
                    await request('duplicate_repeat', p, dict(success=True, duplicate=True))
                    await request('conflict', p | dict(code='FF10EF'), dict(success=False,error='request_id_conflict'))
                for fields, error in [({'protocol':'UNKNOWN'},'unsupported_protocol'),({'code':'ZZZZ'},'invalid_code'),({'code':'123456789'},'invalid_code'),({'bits':64},'invalid_bits')]:
                    await request('validation', ir() | fields, dict(success=False,error=error))
            elif before['ok'] and args.mode in ('burst', 'overflow'):
                async def burst_one(i):
                    await asyncio.sleep(i * args.interval / 1000)
                    return await request(args.mode, ir(code='FF5AA5' if i%2==0 else 'FF10EF'), dict(success=True,action='send_ir',duplicate=False))
                await asyncio.gather(*(burst_one(i) for i in range(args.count)))
            after = await ping('ping_after')
        finally:
            reader.cancel()
            await asyncio.gather(reader, return_exceptions=True)
    times = sorted(r['ms'] for r in results if 'ms' in r)
    import math
    summary = dict(total=len(results), passed=sum(r['ok'] for r in results), failed=sum(not r['ok'] for r in results), heap_before=before.get('response',{}).get('free_heap'), heap_after=after.get('response',{}).get('free_heap'))
    if args.mode in ('burst', 'overflow'):
        batch = [r for r in results if r['test'] == args.mode]
        executed = sum(r['ok'] and r.get('response', {}).get('success') is True for r in batch)
        rejected = sum(r['ok'] and r.get('response', {}).get('error') == 'queue_full' for r in batch)
        summary.update(ir_executed=executed, queue_full=rejected,
                       overflow_observed=rejected > 0, batch_complete=len(batch) == args.count and all("response" in r for r in batch), batch_results=len(batch))
    summary["unmatched_or_late_responses"] = len(late)
    if times:
        summary.update(min_ms=min(times), mean_ms=round(statistics.mean(times),1), max_ms=max(times), p95_ms=times[math.ceil(.95*len(times))-1])
    print(json.dumps(summary, indent=2))
    Path(args.report).write_text(json.dumps(dict(summary=summary,results=results,late_responses=late),indent=2),encoding='utf-8')
    return int(summary['failed'] > 0 or (args.mode == 'overflow' and (not summary['overflow_observed'] or not summary['batch_complete'] or not summary['ir_executed'])))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mode', choices=['ping','functional','burst','overflow'], default='ping')
    parser.add_argument('--count', type=int, choices=[4,8,16,32], default=4)
    parser.add_argument('--interval', type=float, default=0, help='Milliseconds between scheduled publishes')
    parser.add_argument('--timeout', type=float, default=30)
    parser.add_argument('--publish-timeout', type=float, default=30)
    parser.add_argument('--max-inflight', type=int, default=4)
    parser.add_argument('--report', default='mqtt-report.json')
    args=parser.parse_args()
    if args.interval < 0 or args.timeout <= 0 or args.publish_timeout <= 0 or args.max_inflight < 1:
        parser.error('Invalid interval or timeout')
    try:
        return asyncio.run(run(args))
    except (KeyError, aiomqtt.MqttError, OSError) as exc:
        print(f'Test aborted: {exc}')
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
