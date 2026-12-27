# A library refines a class only where the running Ruby lacks a method. The
# branch never runs, so the refinement is never made and `using` of its
# module does nothing.
require "strscan"
module Lib
  module Parsers
    unless [].respond_to?(:tally)
      module EnumerableTally
        refine Enumerable do
          def tally
            counts = {}
            each { |item| counts[item] = (counts[item] || 0) + 1 }
            counts
          end
        end
      end
      using EnumerableTally
    end

    if StringScanner::Version < "3.0.8"
      module StringScannerCaptures
        refine StringScanner do
          def captures
            values_at(*(1...size))
          end
        end
      end
      using StringScannerCaptures
    end
    def self.count(a) = a.tally
  end
end
module Late
  if ARGV.size > 5
    refine String do
      def shout = upcase
    end
  elsif ARGV.size > 4
    refine(Array) { def shout = 1 }
  end
  case RUBY_VERSION
  when /\A1/
    refine Hash do
      def shout = 2
    end
  end
end
using Late
p Lib::Parsers.count([1, 1, 2])
p [1].respond_to?(:shout), "a".respond_to?(:shout)
p Lib::Parsers.const_defined?(:EnumerableTally)
begin
  "a".shout
rescue NoMethodError => e
  puts e.message
end
class In
  using Late
  def x = 1
end
p In.new.x

module Folded
  if RUBY_VERSION < "2"
    refine Array do
      def folded = 1
    end
  end
end
using Folded
p [1].respond_to?(:folded)
