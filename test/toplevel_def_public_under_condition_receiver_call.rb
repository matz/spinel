# A top-level def made public under a condition the run decides: a call on
# another object reaches it where the word ran, and raises the private
# method's NoMethodError where it did not, whatever the method answers.

class Foo; end

def greet = "old"
def count = 3
def ratio = 1.5
def list = [1, 2]
def pair(a, b) = "#{a}-#{b}"
def hidden = "secret"

public :greet if ARGV.empty?
public :count if ARGV.empty?
public :ratio if ARGV.empty?
public :list if ARGV.empty?
public :pair if ARGV.empty?
public :hidden if ARGV.size > 99

f = Foo.new
p f.greet
p f.greet.size
p f.count + 1
p f.ratio * 2
p f.list.sum
p Foo.new.pair(1, 2)
s = "got " + Object.new.greet
p s
begin
  p f.hidden
rescue NoMethodError => e
  p e.message
end
