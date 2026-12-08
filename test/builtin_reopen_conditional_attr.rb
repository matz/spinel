# An attr_* under a run-time condition in a builtin class's reopening:
# where it runs, its reader and writer use the builtin value's instance
# variables, as an unconditional one's do; where it does not, the
# builtin's own method stands.
class Hash
  attr_accessor :size if ARGV.size > 99
  def merge!(o) = (puts "own merge!"; self)
end
{ a: 1 }.merge!({ b: 2 })
p({ a: 1, b: 2 }.size)

class String
  attr_accessor :tag if ARGV.empty?
end
s = +"abc"
p s.tag
s.tag = :t
p s.tag

class Array
  attr_reader :note unless ARGV.empty?
end
begin
  [1].note
rescue NoMethodError => e
  puts e.message
end
