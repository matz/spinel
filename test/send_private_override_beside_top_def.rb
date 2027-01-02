def check(label) = puts("top check #{label}")
def gate = puts("top gate")
class Base
  def relay(other, name) = other.send(name)
  def twin(name) = Base.pick(self).send(name)
  def twin_public(name) = Base.pick(self).public_send(name)
  def hooks(names) = names.each { |name| Base.call_on(self, name) }
  def own_hooks(names) = names.each { |name| send(name) }
  def self.pick(object) = object.itself
  def self.call_on(object, name) = object.send(name)
  def self.make(kind) = kind.new
end
class Books < Base
  def initialize = @who = "Books"

  private

  def check = puts("#{@who} check")
  def gate = puts("#{@who} gate")
end
class Plain < Base; end
def try(label)
  print label, ": "
  yield
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
typed = Books.new
base = [Books.new, Plain.new].first
try("typed") { typed.send(:check) }
try("typed computed") { typed.send(%i[check gate].first) }
try("base") { base.send(%i[check gate].last) }
[Books.new, Plain.new].each do |o|
  %i[check gate].each do |n|
    try("#{o.class} relay #{n}") { Plain.new.relay(o, n) }
    try("#{o.class} twin #{n}") { o.twin(n) }
    try("#{o.class} twin_public #{n}") { o.twin_public(n) }
    try("#{o.class} hooks #{n}") { o.hooks([n]) }
    try("#{o.class} own_hooks #{n}") { o.own_hooks([n]) }
  end
end
check("direct")
