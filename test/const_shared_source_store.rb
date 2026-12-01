# A String Array constant assigned from a method that answers a global, a
# constant, a class variable or another such method holds the same Array:
# a store of another class through the constant (directly, by a literal
# const_get or by a run-time name's) shows through the source, as CRuby's
# does. A method that builds a new Array is copied as before.
$source = ["a", "b"]
def source = $source
ITEMS = source
Object.const_get(["ITEMS"][ARGV.length])[0] = :x
p ITEMS
p $source

SRC = ["c", "d"]
def src_const = SRC
LIST = src_const
LIST << :y
p LIST
p SRC

class Hold
  @@rows = ["e", "f"]
  def self.rows = @@rows
  def self.show = p(@@rows)
end
def rows = Hold.rows
ROWS = rows
Object.const_get(:ROWS)[1] = :v
p ROWS
Hold.show

$deep = ["g"]
def deep_inner = $deep
def deep = deep_inner
DEEP = deep
DEEP.push(:z)
p DEEP
p $deep

def via_local = $deep
x = via_local
x[0] = 4
p x
p $deep

def fresh = ["h", "i"]
FRESH = fresh
FRESH[0] = :w
p FRESH
p fresh
