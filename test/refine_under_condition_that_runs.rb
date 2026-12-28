# spinel: not-cruby: CRuby makes the refinement, where Spinel raises NotImplementedError
# A `refine` in a branch the program does run raises where it runs.
module RucText
  if ARGV.empty?
    begin
      refine String do
        def shout = upcase
      end
    rescue NotImplementedError => e
      puts "not here"
    end
  end
end
module RucList
  def self.ready = 1
end
begin
  module RucLate
    unless ARGV.size > 3
      refine Array do
        def shout = 1
      end
    end
  end
rescue NotImplementedError => e
  puts e.message
end
using RucLate
p [1].respond_to?(:shout)
