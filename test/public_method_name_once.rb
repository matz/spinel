class Source
  def initialize
    p :new
  end
  def read = 1
  def self.hide
    private :read
  end
end

Source.hide unless ARGV.empty?
p((Source.new.public_method(:read).name rescue $!.class))
