# The presence of an early override on a sibling must not hide a later
# first definition on the class of this receiver.
class Base
  def read = yield(1)
  def capture = [method(:read).unbind].first

  def parent
    saved = method(:read)
    p saved.super_method&.owner
  end
end
class Early < Base
  def read = yield(2)
end
class Late < Base
end

Early.new.parent
obj = Late.new
obj.parent
p obj.capture.bind_call(obj) { |x| x * 10 }
class Late
  def read = yield(3)
end
obj.parent
p obj.capture.bind_call(obj) { |x| x * 10 }
Base.new.parent
