class C
  def saved = 7
  protected :saved
  def self.made = 8
  class << self
    protected :made
  end
end
class D < C
end
class E
end

c = C.new
pr = proc { c.saved }
pr << proc { 1 } if ARGV.size > 99
p c.instance_exec(&pr)
p D.new.instance_exec(&pr)
p D.new.instance_eval(&pr)
[-> { pr.call }, -> { E.new.instance_exec(&pr) }, -> { C.instance_exec(&pr) }].each do |f|
  f.call
rescue NoMethodError => e
  p e.message
end

cp = proc { C.made }
cp << proc { 1 } if ARGV.size > 99
p C.instance_exec(&cp)
p D.instance_exec(&cp)
[-> { cp.call }, -> { E.instance_exec(&cp) }, -> { c.instance_exec(&cp) }].each do |f|
  f.call
rescue NoMethodError => e
  p e.message
end

p c.instance_exec { c.saved }
p c.instance_exec(c) { |o| o.saved }
