# A computed name sent to self in a base class, where the program has a method outside any class
# by that name: the object's own method runs.
def show(label) = puts("top show #{label}")
def check(label) = puts("top check #{label}")
def only_top = puts("only top")

class Base
  def run(name) = send(name)
  def run_dunder(name) = __send__(name)
  def run_public(name) = public_send(name)
  def run_method(name) = method(name).call
  def run_args(name, *args) = send(name, *args)
  def self.run_on(object, name) = object.send(name)
end

class Books < Base
  def show = puts("Books show")

  private

  def check = puts("Books check")
end

class Plain < Base; end

def try(label)
  print label, ": "
  yield
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

[Books.new, Plain.new].each do |object|
  %i[show check].each do |name|
    try("#{object.class} send #{name}") { object.run(name) }
    try("#{object.class} __send__ #{name}") { object.run_dunder(name) }
    try("#{object.class} public_send #{name}") { object.run_public(name) }
    try("#{object.class} method #{name}") { object.run_method(name) }
    try("#{object.class} run_on #{name}") { Base.run_on(object, name) }
  end
  try("#{object.class} only_top") { object.run(:only_top) }
  try("#{object.class} args") { object.run_args(:show, 1) }
end
show("direct")
check("direct")
