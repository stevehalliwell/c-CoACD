---
"id": "01a28126-77ae-7c6c-8b6d-797115fa6cc4"
"name": "port-ordered-hull-to-c99"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Port the local ordered hull kernel to strict C99, keeping grid arithmetic, emission order, and scratch contracts."
"tags": []
"status": "needs-refinement"
"priority": 0
"depends_on": ["tasks/convert-clipping-to-explicit-scratch"]
---
## Outcome

Convert the local ordered hull to strict C99. Preserve grid arithmetic, topology and emission order, short-span behavior, and the Ole Kniemeyer notice. Leave caller-owned storage policy outside the kernel.
