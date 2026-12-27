# const_get and const_defined? with a computed name on several classes, whose
# lookups reach the same top-level constants.
class First; end
class Second; end
module Third; end
class Holder
  OWN = :own
  TOP = :holder_top
  class Nested; end
end
class Below < Holder; end
module Outer
  class Inner; end
end
TOP = 1

def first(n) = First.const_get(n)
def second(n) = Second.const_get(n)
def third(n) = Third.const_get(n)
def below(n) = Below.const_get(n)
def inner(n) = Outer::Inner.const_get(n)
def first_only(n) = First.const_get(n, false)
def first_def(n) = First.const_defined?(n)
def second_def(n) = Second.const_defined?(n)
def below_def(n) = Below.const_defined?(n)

def try
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

def ask(name)
  puts name
  try { first(name) }
  try { second(name) }
  try { third(name) }
  try { below(name) }
  try { inner(name) }
  try { [first_def(name), second_def(name), below_def(name)] }
end

%w[TOP OWN Nested Late Second Missing Outer::Inner].each { |n| ask(n) }
try { first_only("TOP") }

# a constant that is written after the first calls
Late = 5
%w[TOP OWN Late].each { |n| ask(n) }
