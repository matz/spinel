# A class-side method_missing that the program takes away again: a call of
# an Object method whose def has not run yet raises NoMethodError.
class KF; def self.method_missing(n, *a) = "mm:#{n}"; end
class << KF; remove_method :method_missing; end
def call_kf = KF.cm_m
begin
  puts call_kf
rescue NoMethodError => e
  puts "NoMethodError #{e.name}"
end
class Object; def cm_m = "object m"; end
puts call_kf
