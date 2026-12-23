# Kernel#global_variables answers the globals CRuby holds from the start and
# the ones the program uses, with $1.. for the groups of the last match.
$used = 1
$other ||= 2
$multi, $more = 3, 4
alias $nick $used

gv = global_variables
p gv.class, gv.size == gv.uniq.size, gv.all?(Symbol)
%i[$used $other $multi $more $nick].each { |g| puts "#{g} #{gv.include?(g)}" }
%i[$stdin $stdout $stderr $0 $PROGRAM_NAME $LOAD_PATH $~ $_ $!].each do |g|
  puts "#{g} #{gv.include?(g)}"
end
p gv.include?(:$nowhere), gv.include?(:$1)
p gv.map(&:to_s).grep(/\A\$[a-z]+\z/).sort

# each call makes a new Array
gv << :x
p global_variables.include?(:x), global_variables.frozen?

p Kernel.global_variables.include?(:$used)
p ::Kernel.global_variables.include?(:$used)
p self.global_variables.include?(:$used)
p send(:global_variables).include?(:$used)
p defined?(global_variables)

def groups(s)
  s =~ /(a)(x)?(b)/
  global_variables.grep(/\A\$[1-9]/).sort
end
p groups("ab"), groups("axb"), groups("zz")
p global_variables.grep(/\A\$[1-9]/)
"q" =~ /(q)/
p global_variables.grep(/\A\$[1-9]/)

class Reader
  def read = global_variables.include?(:$used)
  def self.read = global_variables.include?(:$used)
end
p Reader.new.read, Reader.read
p(-> { global_variables.include?(:$used) }.call)

# a program's own method of the name keeps its call
class Mine
  def global_variables = [:mine]
  def ask = global_variables
end
p Mine.new.global_variables, Mine.new.ask
