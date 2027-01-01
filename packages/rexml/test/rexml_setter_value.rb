# REXML::Text#parent=, Attribute#normalized= and Element#text= match CRuby's
# return values when called with send or through a Method.
# spinel: share
require "rexml/document"

# Has the same writers, so a call on either class finds its method at run time.
class Settings
  def parent=(v); @parent = v; end
  def normalized=(v); @normalized = v; end
  def text=(v); @text = v; end
end

def set_parent(x, v) = [x.send(:parent=, v), x.method(:parent=).call(v)]
def set_normalized(x, v) = [x.send(:normalized=, v), x.method(:normalized=).call(v)]
def set_text(x, v) = [x.send(:text=, v), x.method(:text=).call(v)]

el = REXML::Element.new("a")
cooked = REXML::Text.new("hello")
raw = REXML::Text.new("world", false, nil, true)
p cooked.send(:parent=, el), cooked.method(:parent=).call(el), cooked.parent.equal?(el)
p raw.send(:parent=, el), raw.method(:parent=).call(el), raw.parent.equal?(el)
p raw.send(:parent=, nil), raw.method(:parent=).call(nil), raw.parent

attr = REXML::Attribute.new("k", "v")
p attr.send(:normalized=, "v2"), attr.to_s
p attr.method(:normalized=).call("v3"), attr.to_s

p el.send(:text=, "hi").equal?(el), el.text
p el.method(:text=).call(REXML::Text.new("yo")).equal?(el), el.text
p el.send(:text=, nil).equal?(el), el.text

s = Settings.new
p set_parent(s, "p"), set_parent(cooked, el), set_parent(raw, el)
p set_normalized(s, "n"), set_normalized(attr, "v4"), attr.to_s
p set_text(s, "t")
t1, t2 = set_text(el, "done")
p [t1.equal?(el), t2.equal?(el)], el.text

# Direct assignment still gives the right-hand side.
p (cooked.parent = el).equal?(el), (attr.normalized = "v5"), (el.text = "end")
