# Time.at of an undefined constant, a class or a boolean: the argument's NameError or CRuby's TypeError, on the
# constant and on a held Time.
module M; end
class Holder
  def initialize(k) = @k = k
  def undefined = @k.at(MISSING)
  def in_path = @k.at(M::MISSING)
  def zone = @k.at(0, in: MISSING)
  def path_zone = @k.at(0, in: M::MISSING)
end
class Unrun
  def initialize(k) = @k = k
  def never = @k.at(MISSING)
end
def undefined(k) = k.at(MISSING)
def in_path(k) = k.at(M::MISSING)
def zone(k) = k.at(0, in: MISSING)
def path_zone(k) = k.at(0, in: M::MISSING)
def try
  r = yield
  p r.class
rescue NameError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

try { Time.at(MISSING) }
try { Time.at(M::MISSING) }
try { Time.at((MISSING)) }
try { Time.at(0, in: MISSING) }
try { Time.at(0, in: M::MISSING) }

k = Time
try { k.at(MISSING) }
try { k.at(M::MISSING) }
try { k.at(0, in: MISSING) }
try { k.at(0, in: M::MISSING) }

try { undefined(Time) }
try { in_path(Time) }
try { zone(Time) }
try { path_zone(Time) }

h = Holder.new(Time)
try { h.undefined }
try { h.in_path }
try { h.zone }
try { h.path_zone }
Unrun.new(Time)

try { Time.at(String) }
try { Time.at(Holder) }
try { Time.at(k) }
try { Time.at(true) }
try { Time.at(false) }
p Time.at(5).to_i, k.at(1.5).to_f
