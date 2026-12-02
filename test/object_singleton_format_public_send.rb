# A public singleton method on Object (`def self.format`) must stay in the
# class-side candidate list of a root instance method's `public_send` even when
# another class (`class K < BasicObject`) already occupies the plain class-side
# representative slot.
class Object
  def self.format(fmt, n) = [:object_format, fmt, n]
  def probe = public_send(:format, "%d", 3)
end

class K < BasicObject; end

p Object.probe
begin
  K.probe
rescue NoMethodError => e
  p [e.name, e.receiver]
end
