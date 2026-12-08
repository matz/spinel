module Vs
  class PresenceValidator
    def self.tag = "presence"
  end
end

class Person
  include Vs
end

class Late; end
Late.include(Vs)

class Own
  class Inner
    def self.tag = "inner"
  end
end

class Parent
  include Vs
end

class Child < Parent; end

class Plain < Own
  Y = 1
end

def pick(names, i) = names[i]

names = ["PresenceValidator", "Inner", "Missing", "Y"]
names.each_index do |i|
  n = pick(names, i)
  begin
    v = Person.const_get(n)
    puts "Person.#{n} -> #{v.respond_to?(:tag) ? v.tag : v}"
  rescue NameError => e
    puts "Person.#{n} raises #{e.message}"
  end
  puts "Person.#{n} defined #{Person.const_defined?(n)}"
end
names.each_index do |i|
  n = pick(names, i)
  begin
    v = Late.const_get(n)
    puts "Late.#{n} -> #{v.respond_to?(:tag) ? v.tag : v}"
  rescue NameError => e
    puts "Late.#{n} raises #{e.message}"
  end
  puts "Late.#{n} defined #{Late.const_defined?(n)}"
end
names.each_index do |i|
  n = pick(names, i)
  begin
    v = Own.const_get(n)
    puts "Own.#{n} -> #{v.respond_to?(:tag) ? v.tag : v}"
  rescue NameError => e
    puts "Own.#{n} raises #{e.message}"
  end
  puts "Own.#{n} defined #{Own.const_defined?(n)}"
end
names.each_index do |i|
  n = pick(names, i)
  begin
    v = Child.const_get(n)
    puts "Child.#{n} -> #{v.respond_to?(:tag) ? v.tag : v}"
  rescue NameError => e
    puts "Child.#{n} raises #{e.message}"
  end
  puts "Child.#{n} defined #{Child.const_defined?(n)}"
end
names.each_index do |i|
  n = pick(names, i)
  begin
    v = Plain.const_get(n)
    puts "Plain.#{n} -> #{v.respond_to?(:tag) ? v.tag : v}"
  rescue NameError => e
    puts "Plain.#{n} raises #{e.message}"
  end
  puts "Plain.#{n} defined #{Plain.const_defined?(n)}"
end
