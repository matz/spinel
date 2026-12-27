# eval or class_eval of a runtime string where the receiver has no such method: NoMethodError, or nil past `&.`.
src = ARGV.empty? ? "1" : "2"
def attempt
  p yield
rescue NoMethodError => e
  puts "NoMethodError"
end
x = nil
attempt { x&.send(:eval, src) }
NONE = nil
ONE = 1
TEXT = "a"
LIST = [1]
OBJ = Object.new
NO = false
attempt { NONE&.class_eval(src) }
attempt { NONE.class_eval(src) }
attempt { ONE.class_eval(src) }
attempt { TEXT.module_eval(src) }
attempt { LIST.class_eval(src) }
attempt { OBJ.class_eval(src) }
attempt { NO.class_eval(src) }

class Blank < BasicObject
  def go(s) = self.eval(s)
end
attempt { Blank.new.go(src) }
attempt { Blank.new.__send__(:eval, src) }
