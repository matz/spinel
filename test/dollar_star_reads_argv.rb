p $*.size
p $*
p $*[0]
$*.each { |a| puts a }
p $*.equal?(ARGV)
p $*.map(&:upcase)
def count_args = $*.length
p count_args
