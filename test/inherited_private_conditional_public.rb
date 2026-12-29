# A `public` under a condition on a method a superclass or a module defines private: the method stays private
# until the word runs.
def t(what)
  puts "#{what}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{what}: #{e.message}"
end

class Base1
  private def off = 1
end
class Under1 < Base1
  public :off if ARGV.size == 9
end
t("inherited, not run") { Under1.new.off }

class Base2
  private def on(a) = a + 2
end
class Under2 < Base2
  public :on if ARGV.empty?
end
t("inherited, run") { Under2.new.on(1) }

module Mix3
  private def moff = 3
end
class Under3
  include Mix3
  public :moff if ARGV.size == 9
end
t("module, not run") { Under3.new.moff }

module Mix4
  private def mon = 4
end
class Under4
  include Mix4
  public :mon if ARGV.empty?
end
t("module, run") { Under4.new.mon }

class Base5
  private def both = 5
end
class Under5 < Base5
  public :both if ARGV.empty?
  private :both if ARGV.empty?
end
t("public then private") { Under5.new.both }

class Base6
  private def late = 6
end
class Under6 < Base6
end
u6 = Under6.new
t("before the word") { u6.late }
class Under6
  public :late if ARGV.empty?
end
t("after the word") { u6.late }

class Base7
  private def sent = 7
end
class Under7 < Base7
  public :sent if ARGV.size == 9
end
t("public_send, not run") { Under7.new.public_send(:sent) }
t("send, not run") { Under7.new.send(:sent) }
t("the superclass") { Base7.new.sent }
