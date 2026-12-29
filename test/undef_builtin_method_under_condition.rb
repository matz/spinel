# An undef of a builtin's method in a class body under an if: the method is
# there until the body runs, and stays where the condition is false.
def try
  p yield
rescue NameError => e
  puts e.class, e.message
end

class Kept < Array
  def bare = size
  def own = self.size
end
class KeptBelow < Kept; end
class Gone < Array
  def bare = length
  def own = self.length
end
class GoneBelow < Gone; end
class Text < String
  def bare = upcase
  def own = self.upcase
end
class Oops < StandardError
  def bare = message
  def own = self.message
end

def all
  [Kept, KeptBelow, Gone, GoneBelow].each do |k|
    o = k.new
    try { o.bare }
    try { o.own }
  end
  try { Kept.new.size }
  try { Gone.new.length }
  t = Text.new("ab")
  try { t.bare }
  try { t.own }
  try { t.upcase }
  e = Oops.new("cd")
  try { e.bare }
  try { e.own }
  try { e.message }
end
all

unless ARGV.empty?
  class Kept
    undef_method :size
  end
end
all

if ARGV.empty?
  class Gone
    undef_method :length
  end
else
  class Gone
    undef_method :push
  end
end
all

if ARGV.size > 3
  class Text
    undef_method :downcase
  end
elsif ARGV.empty?
  class Text
    undef upcase
  end
  class Oops
    undef_method :message
  end
end
all
try { Gone.new.push(1).first }
try { Text.new("AB").downcase }
