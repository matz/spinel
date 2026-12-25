# A bare constant in a reopened builtin class is found in a module mixed into
# a builtin above it, and not where nothing above it has one.
module Deep; D = :deep; end
module Marks
  include Deep
  Q = 5
  NAMES = %w[a b]
end
module Order; LOW = -1; end
module Firsts; F = :first; end
module Aside; ONLY = 1; end

class Numeric; include Marks; end
module Comparable; include Order; end
class Exception; prepend Firsts; end
class String; include Aside; end

class Integer
  def q = Q
  def q_twice = [1].map { |x| x * Q + Q }
  def names = NAMES.join("-")
  def deep = D
  def low = LOW
  def only = ONLY
  def self.cq = Q
  def has = [defined?(Q), defined?(ONLY)]
end
class Float
  def q = Q + 1
end
class Rational
  def q = Q
end
class StandardError
  def f = F
end
class Symbol
  def low = LOW
  def q = Q
end
class Count < Numeric
  def q = Q
end

def try
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

try { 3.q }
try { 3.q_twice }
try { 3.names }
try { 3.deep }
try { 3.low }
try { 3.only }
try { Integer.cq }
try { 3.has }
try { 1.5.q }
try { 3r.q }
try { StandardError.new("x").f }
try { :a.low }
try { :a.q }
try { Count.new.q }
