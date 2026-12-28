# A send by a name only the run makes, of a builtin the program's code never
# names: the method is there, as respond_to? says, so the send is not
# supported rather than undefined. What CRuby has no answer for stays its
# NoMethodError.
class Plain
  def own = "own"
  def bare(n, *a) = send(n, *a)
  def self.bare(n) = send(n)
end
class Blank < BasicObject
  def own = "blank"
end
class Gone
  undef_method :clone
end
class Hook
  def method_missing(n, *a) = "hook #{n}"
  def respond_to_missing?(n, priv = false) = true
end
def t(label)
  r = yield
  puts "#{label}: answered #{r.class}"
rescue NotImplementedError
  puts "#{label}: answered or not supported"
rescue NoMethodError => e
  puts "#{label}: #{e.message}"
end
# (a name CRuby answers: either word is right here, NoMethodError is not)
def there(label)
  yield
  puts "#{label}: there"
rescue NotImplementedError => e
  puts "#{label}: there"
rescue NoMethodError => e
  puts "#{label}: missing, #{e.message}"
end
%w[METHODS SINGLETON_METHODS INSTANCE_VARIABLES THEN TO_ENUM].each do |u|
  n = u.downcase
  puts "#{n} #{Plain.new.respond_to?(n)} #{5.respond_to?(n)}"
  there("object #{n}") { Plain.new.public_send(n) }
  there("bare #{n}") { Plain.new.bare(n) }
  there("class #{n}") { Plain.bare(n) }
  there("integer #{n}") { 5.public_send(n) }
  there("nil #{n}") { nil.public_send(n) }
  there("boxed #{n}") { [Plain.new, "s", 1.5].each { |o| o.public_send(n) } }
  t("blank #{n}") { Blank.new.__send__(n) }
end
there("argument") { Plain.new.public_send("INSTANCE_VARIABLE_GET".downcase, :@a) }
there("splat") { Plain.new.bare("INSTANCE_VARIABLE_GET".downcase, *[:@a]) }
there("private by send") { Plain.new.send("SRAND".downcase) }
t("private by public_send") { Plain.new.public_send("SRAND".downcase) }
t("nowhere") { Plain.new.public_send("NOWHERE".downcase) }
t("nowhere integer") { 5.public_send("NOWHERE".downcase, 1) }
t("undefined") { Gone.new.public_send("CLONE".downcase) }
puts Hook.new.public_send("NOWHERE".downcase), Plain.new.public_send("OWN".downcase), Blank.new.__send__("OWN".downcase)
