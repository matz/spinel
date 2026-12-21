# The only capture runs after replacement. The old body is unreachable.
class Reader
  def read = yield(self.singleton_class.ancestors)
  def capture = method(:read)
  def read = yield(:new)
end

saved = Reader.new.capture
p saved.call { |v| v }, saved.super_method.nil?

# A later replacement can be unreachable too.
class Writer
  def write = yield(:old)
  def capture = method(:write)
end
p Writer.new.capture.super_method.nil?
class Writer
  def write = yield(self.singleton_class.ancestors)
end

# A missing-method hook keeps a fallback with no block wrapper.
class Hooked
  def respond_to_missing?(name, priv = false) = true
  def capture = method(:fetch)
  def fetch = yield(:one)
  def fetch = yield(:two)
end
p Hooked.new.capture.super_method.nil?
