# A rescue arm naming a class alias (`App::Occupied = Lib::Busy`) in a
# program with a computed const_get (json's, which may read the alias before
# its assignment: LocalVar.const_early): the arm still matches the class,
# also under another leaf name, and a read before the assignment is a
# NameError.
require "json"

module Lib
  class Busy < StandardError
  end
end

module App
end

def try
  raise Lib::Busy, "busy"
rescue App::Busy => e
  puts "rescued: #{e.message}"
end

def try_other_leaf
  raise Lib::Busy, "busy"
rescue App::Occupied => e
  puts "rescued by another leaf: #{e.message}"
end

begin
  try
rescue NameError => e
  puts "NameError: #{e.message}"
end

module App
  Busy = Lib::Busy
  Occupied = Lib::Busy
end

try
try_other_leaf
begin
  raise App::Occupied, "raised by the alias"
rescue Lib::Busy => e
  puts "#{e.class}: #{e.message}"
end
