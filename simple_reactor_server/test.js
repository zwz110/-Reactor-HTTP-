import http from 'k6/http';
import { check, sleep } from 'k6';

export const options = {
  stages: [
    { duration: '30s', target: 5000 },   // 30 秒缓慢爬到 5000
    { duration: '30s', target: 10000 },  // 30 秒爬到 10000
    { duration: '30s', target: 20000 },  // 30 秒爬到 20000
    { duration: '30s', target: 20000 },  // 保持 20000 并发 30 秒
    { duration: '10s', target: 0 },      // 优雅退出
  ],
  noConnectionReuse: false,
  thresholds: {
    'http_req_duration': ['p(95)<100'],   // 95% 请求 < 100ms
    'http_req_failed': ['rate<0.05'],     // 错误率 < 5%
  },
};

// 全局 params：避免每次函数执行重建，提升复用率
const params = {
  headers: {
    'Host': 'localhost:5005',
    'Connection': 'keep-alive',
  },
  timeout: '1s',  // 降低超时，更容易发现问题
};

export default function () {
  const res = http.get('http://localhost:5005/index.html', params);
  check(res, {
    '状态码是 200': (r) => r.status === 200,
    '响应时间 < 100ms': (r) => r.timings.duration < 100,
    '响应体非空': (r) => r.body && r.body.length > 0,
  });
  sleep(0.01);
}