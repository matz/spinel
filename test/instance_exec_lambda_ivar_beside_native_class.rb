require "stringio"

def run_ie(obj, fn)
  obj.instance_exec(&fn)
end

class Holder
  def initialize
    @flag = false
    @count = 0
  end

  def make_cb
    -> { @flag = true }
  end

  def make_each_cb
    -> { [1, 2].each { @count = @count + 1 } }
  end

  def count
    @count
  end

  def flag
    @flag
  end
end

objs = [Holder.new, StringIO.new]
fns = [-> { 1 }, -> { 2 }]
run_ie(objs[rand(2)], fns[rand(2)])
h = Holder.new
h.make_cb.call
p h.flag
h.make_each_cb.call
p h.count
