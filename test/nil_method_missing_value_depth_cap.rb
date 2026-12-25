class NilClass
  def method_missing(name, *args)
    "nil_mm:#{name}"
  end
end
class Item; def ping(x); "item:#{x}"; end; end
def empty_helper; end
def go(flag)
  v0 = flag ? Item.new : empty_helper
  v1 = v0
  v2 = v1
  v3 = v2
  v4 = v3
  v5 = v4
  v6 = v5
  v7 = v6
  v8 = v7
  v9 = v8
  v10 = v9
  v11 = v10
  v12 = v11
  v13 = v12
  v13.ping(1)
end
p go(true), go(false)
