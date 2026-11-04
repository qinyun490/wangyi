import json

path = 'D:/UEwork/wangyi/index.json'
with open(path, 'r', encoding='utf-8') as f:
    data = json.load(f)

target = 'project/Source/wangyi/Public/Systems/MJGameConfigData.h'
existing_paths = set(d['path'] for d in data['debtFiles'])

if target not in existing_paths:
    data['debtFiles'].append({
        'path': target,
        'rule': '§5.1 文件头契约块',
        'reason': '文件头无契约注释',
        'priority': '中'
    })
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(data, f, ensure_ascii=False, indent=2)
    print(f'Added {target} to debtFiles')
else:
    print(f'{target} already in debtFiles')