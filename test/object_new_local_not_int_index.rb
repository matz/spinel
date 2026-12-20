# A local holding Object.new or BasicObject.new, read only where an Integer
# goes, is no Integer: the index raises CRuby's TypeError.
o = Object.new
p(begin; [10, 20, 30][o]; rescue TypeError => e; e.message; end)
q = BasicObject.new
p(begin; [10, 20, 30][q]; rescue TypeError => e; e.message; end)
r = Object.new
p(begin; "abc"[r]; rescue TypeError => e; e.message; end)
