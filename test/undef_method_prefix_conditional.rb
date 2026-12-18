# A failed lookup must leave the entire suffix intact.
begin
  class Absent
    if ARGV.length > 0
      def first = 1
    end
    def last = 2
    undef first, missing, last
  end
rescue NameError => e
  p e.name, e.receiver, e.name.frozen?, e.message
end
p Absent.new.last

begin
  class Present
    if ARGV.empty?
      def first = 1
    end
    def last = 2
    def self.method_undefined(name) = p(name)
    undef_method :first, :missing, :last
  end
rescue NameError => e
  p e.name, e.receiver, e.name.frozen?
end
p Present.new.last
