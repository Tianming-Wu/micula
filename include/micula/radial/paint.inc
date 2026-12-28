inline void RadialChart::Paint(const Painter &p) {
    const auto f = Bounds();
    if (!(f.radius > 0)) return;
    auto scene = Build(f);
    const auto hot = hover && enabled ? scene.Hit(pointer_) : nullptr;
    PathStyle style;
    style.fill = true;
    for (auto &face : scene.faces) {
        auto ink = face.ink;
        if (face.node && (face.node == selected_ || Under(hot,face.node)))
            ink = Mix(ink, Rgb(0xffffff,ink.a), .19f *
                (hot == hot_ && face.node != selected_ && Motion(animation.highlight) ? highlight_.value : 1.f));
        Painter::Path path(p,face.polygon.front());
        for (size_t i=1; i<face.polygon.size(); ++i) path.LineTo(face.polygon[i]);
        path.Close();
        if (path.Finish()) p.DrawPath(path,ink,style);
    }
    if (f.hole > 0) {
        const float w = f.hole*.8f, h = (std::max)(0.f, f.hole*f.scale*.56f-f.thickness*.5f);
        const auto box = Rect(f.center.x-w,f.center.y-h+f.thickness*.5f,2*w,2*h);
        if (drawCenter) drawCenter(p,box);
        else {
            const auto &text = focus_ != &root_ ? focus_->name : centerText;
            const float tw = (std::min)(2*w,p.MeasureWidth(text,p.font->bodyStrong)+2);
            if (tw > 0 && h > 0)
                p.Text(text,Rect(f.center.x-tw*.5f,box.top,tw,2*h),p.font->bodyStrong,p.pal->textPrimary);
        }
    }
    std::sort(scene.captions.begin(),scene.captions.end(),[](auto &a,auto &b) { return a.elbow.y < b.elbow.y; });
    float last[2] = {rect.top-10,rect.top-10};
    for (auto &caption : scene.captions) {
        const auto at = caption.elbow;
        const bool right = at.x >= f.center.x;
        const float y = (std::max)((std::min)(at.y,rect.bottom-9),last[right]+19);
        if (y > rect.bottom-9) continue;
        last[right] = y;
        const float x = right ? rect.right-f.gutter : rect.left+f.gutter;
        const float width = (std::min)(f.gutter-10, p.MeasureWidth(caption.text,p.font->caption)+2);
        p.Line(caption.anchor.x,caption.anchor.y,at.x,at.y,caption.ink,1);
        p.Line(at.x,at.y,x,y,caption.ink,1);
        p.Line(x,y,x+(right ? 5.f : -5.f),y,caption.ink,1);
        p.Text(caption.text,Rect(right ? x+8 : x-8-width,y-9,width,18),p.font->caption,p.pal->textPrimary);
    }
    if (!hot || !tooltip || Width(rect)<40 || Height(rect)<32) return;
    wchar_t buf[64];
    swprintf(buf,64,L"   %.5g",hot->Value());
    auto text = hot->name + buf;
    const float w = (std::min)(Width(rect),p.MeasureWidth(text,p.font->body)+22);
    const float x = std::clamp(pointer_.x-w*.5f,rect.left,(std::max)(rect.left,rect.right-w));
    const float y = std::clamp(pointer_.y-42,rect.top,rect.bottom-30);
    const auto box = Rect(x,y,w,30);
    p.FillRound(box,5,p.pal->flyoutBg);
    p.StrokeRound(box,5,p.pal->flyoutStroke);
    p.Text(text,Rect(x+10,y,w-20,30),p.font->body,p.pal->textPrimary);
}
