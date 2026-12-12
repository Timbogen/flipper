"""Callouts for the fixed 9.3-inch orthographic assembly view."""
from PIL import Image, ImageDraw, ImageFont


def annotate(image):
    s = image.height / 733
    def point(x,y):
        return round(x*s),round(y*s)

    def font(sz, bold=False):
        for path in ("/System/Library/Fonts/Supplemental/Arial"+(" Bold" if bold else "")+".ttf",
                     "DejaVuSans"+("-Bold" if bold else "")+".ttf"):
            try:
                return ImageFont.truetype(path,round(sz*s))
            except OSError:
                continue
        raise OSError("Install DejaVu Sans or Arial for the annotated assembly view")

    ink, gray, accent = "#17212d", "#465768", "#006e65"
    paper = Image.new("RGB",point(716,856),image.getpixel((0,0)))
    paper.paste(image,point(156,63))
    draw = ImageDraw.Draw(paper)
    def label(x,y,txt,size,color=ink,bold=False,anchor="lm"):
        draw.text(point(x,y),txt,font=font(size,bold),fill=color,anchor=anchor)
    def line(points,color):
        draw.line([point(*p) for p in points],fill=color,width=max(1,round(.7*s)))

    label(32,38,"VOID",26,ink,True)
    label(112,40,"Tabletop pinball",15,gray)
    label(684,40,"9.3 IN   /   EXPLODED VIEW",11,accent,True,"rm")
    line([(32,67),(684,67)],gray)
    # Anchor points in the unpadded image. Stop clear of the actual part edges.
    rows = [
        ("Shell",111,159,118),
        ("Arcade buttons",172,84,172),
        ("LCD module",284,159,291),
        ("Mounting plate",358,273,356),
        ("Display driver",423,286,424),
        ("GPIO clamp",463,391,458),
        ("Pi retaining clips",487,327,475),
        ("Raspberry Pi 4",527,332,518),
        ("Vented base",625,155,627),
        ("Base screws",688,201,687),
    ]
    for i,(name,y,x,ty) in enumerate(rows,1):
        y+=63
        tx=x+151
        ty+=63
        label(32,y,f"{i:02}",10,accent,True)
        label(55,y,name,13,ink,True)
        line([(185,y),(tx-19,y),(tx,ty)],"#71818e")
        draw.ellipse([point(tx-2.2,ty-2.2),point(tx+2.2,ty+2.2)],fill=accent)
    line([(32,801),(684,801)],gray)
    label(32,824,"Provisional driver plate. Electronics simplified. Wiring and inserts omitted.",11,gray)
    return paper
