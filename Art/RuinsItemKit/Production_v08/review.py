"""Publish the local catalogue from completed Blender export records."""
import ast
import html
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
GROUPS = [
    ('掉落物','drop_shapes'), ('五怪胸甲','armor_shapes'),
    ('地区与通用物品','region_shapes'), ('营地物资、遗物与钥匙','catalog_shapes'),
]

def ordered_ids(module):
    doc = ast.parse((HERE/(module+'.py')).read_text('utf8'))
    return next(ast.literal_eval(n.value) for n in doc.body if isinstance(n,ast.Assign)
                and any(isinstance(t,ast.Name) and t.id=='ITEMS' for t in n.targets))

def source_image(item, module, index):
    if module == 'drop_shapes':
        return ('07',item[:3])
    if module == 'armor_shapes':
        return ('05','Armor')
    if module == 'region_shapes':
        return ('05', ('R1','R2','R3','R4','U')[min(index//4,3) if index < 13 else 4])
    board = {
        'ScoutBow':'A','LanternCaster':'A','TaxSilver':'D','StarRubbing':'D',
        'MistPearl':'D','SunMaul':'H','StoneBolt':'E','GlowRound':'E',
        'FieldWrap':'E','FocusTonic':'E',
    }.get(item)
    return ('04',board) if board else None


def drop_overview():
    from PIL import Image, ImageDraw, ImageFont
    image = Image.new('RGB',(1576,1450),'#242827')
    draw = ImageDraw.Draw(image)
    regular = 'C:/Windows/Fonts/msyh.ttc'
    bold = 'C:/Windows/Fonts/msyhbd.ttc'
    large = ImageFont.truetype(bold,35)
    medium = ImageFont.truetype(bold,22)
    tiny = ImageFont.truetype(regular,17)
    draw.text((28,14),'怪物掉落物 · 正交三视图',font=large,fill='#f1e5d1')
    draw.text((28,67),'左列为常见身体碎片，右列为对应怪物的核心。每件独立取景，组内三图使用同一比例尺。',font=tiny,fill='#c6cec7')
    for index,(item,title) in enumerate(ordered_ids('drop_shapes').items()):
        x = 24 + (index%2)*770
        y = 110 + (index//2)*267
        draw.rounded_rectangle((x,y,x+754,y+254),radius=8,fill='#38403e')
        draw.text((x+14,y+6),title,font=medium,fill='#efdaa9')
        for k,(filename,label) in enumerate([('Front','正视'),('Right','右视'),('Top','俯视')]):
            left = x+10+k*246
            draw.rounded_rectangle((left,y+41,left+239,y+222),radius=3,fill='#676b68')
            with Image.open(HERE/'Items'/item/(filename+'.png')) as src:
                obj=src.convert('RGBA').resize((182,182),Image.Resampling.LANCZOS)
            image.paste(obj,(left+29,y+41),obj)
            draw.text((left+99,y+225),label,font=tiny,fill='#d7dcd4')
    image.save(HERE/'十件掉落物三视图.jpg',quality=93,subsampling=0)

def main():
    sections, links = [], []
    for group,module in GROUPS:
        cards=[]
        for index,(item,title) in enumerate(ordered_ids(module).items()):
            base = f'Items/{item}/'
            record = json.loads((HERE/base/'dimensions.json').read_text('utf8'))
            dimensions = ' × '.join(f'{n:.1f}' for n in record['size_cm'])
            figures = []
            for view,name in [('Front','正视'),('Right','右视'),('Top','俯视'),('Preview','立体预览')]:
                url=base+view+'.png'
                figures.append(f'<figure><a href="{url}"><img loading="lazy" width="768" height="768" src="{url}" alt="{html.escape(title)} · {name}"></a><figcaption>{name}</figcaption></figure>')
            ref = source_image(item,module,index)
            concept = f'<a href="../ConceptReview_v{ref[0]}/{ref[1]}.png">造型原稿</a>' if ref else ''
            cards.append(f'<article id="{item}"><header><h3>{html.escape(title)}</h3><small>{dimensions} cm</small></header><div class="views">{"".join(figures)}</div><footer><a href="{base+item}.blend">Blender 模型</a>{concept}<a href="{base}dimensions.json">尺寸记录</a></footer></article>')
        links.append(f'<a href="#{module}">{group}（{len(cards)}）</a>')
        sections.append(f'<section id="{module}"><h2>{group}</h2>{"".join(cards)}</section>')
    page = '''<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>遗迹物品 · 三视图与模型</title>
<style>*{box-sizing:border-box}body{background:#242827;color:#efeae0;font:16px/1.55 system-ui,"Microsoft YaHei",sans-serif;margin:0}main{max-width:1240px;padding:24px clamp(12px,3vw,40px) 70px;margin:auto}h1,h2,h3,p{margin:0}h1{font-size:clamp(25px,4vw,38px)}h2{margin:28px 0 12px}p{margin:8px 0;color:#cdd0c9}nav,footer{display:flex;flex-wrap:wrap;gap:6px 18px}nav{margin:15px 0}a{color:#efcd97;text-underline-offset:3px}article{border:1px solid #4f5350;border-radius:7px;padding:12px;margin:0 0 14px;background:#2d3230}article header{display:flex;align-items:baseline;justify-content:space-between;gap:10px}small,figcaption{color:#c9ccc6}figure{margin:0;min-width:0;text-align:center}img{width:100%;height:auto;display:block;background:radial-gradient(ellipse at 40% 36%,#787a76,#5c605c);border-radius:3px}figcaption{margin-top:3px}.views{margin:9px 0;display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px}@media(max-width:700px){.views{grid-template-columns:repeat(2,minmax(0,1fr))}}</style><main><h1>遗迹物品 · 三视图与模型</h1><p>每件物品的正视、右视、俯视均为同一模型的等比例平行投影。标注为宽 × 深 × 高，单位为厘米。立体预览单独取景，点击视图可打开原尺寸 PNG。</p>'''
    page += '<nav>' + ''.join(links) + '</nav>' + ''.join(sections) + '</main></html>'
    (HERE/'物品三视图总览.html').write_text(page, 'utf8')
    drop_overview()

if __name__ == '__main__':
    main()
