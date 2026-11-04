import json

path = 'D:/UEwork/wangyi/index.json'
with open(path, 'r', encoding='utf-8') as f:
    data = json.load(f)

existing_paths = set(d['path'] for d in data['debtFiles'])

new_files = [
    {
        'path': 'project/Source/wangyi/Public/GameConfig.h',
        'rule': '§5.1 文件头契约块',
        'reason': '文件头无契约注释',
        'priority': '中'
    },
]

added = 0
for entry in new_files:
    if entry['path'] not in existing_paths:
        data['debtFiles'].append(entry)
        added += 1

with open(path, 'w', encoding='utf-8') as f:
    json.dump(data, f, ensure_ascii=False, indent=2)

print('添加了', added, '个条目到 debtFiles')
print('debtFiles总数:', len(data['debtFiles']))