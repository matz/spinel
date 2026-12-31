# Singleton def on an instance created via a computed constant-path parent
# must not drop the parent expression by retargeting it to a static constant.
class Doc; end

def scope
  puts "scope"
  Object
end

d = scope::Doc.new
def d.m = 7
p d.m
