# A version a BEGIN block makes under a condition: the cells the run reads
# start at 0 ahead of the BEGIN block, which runs first.
x = 1
BEGIN {
  class Base; end
  if ARGV.size < 99
    class Base
      def self.inherited(k) = puts("Base got #{k}")
    end
  end
}
class After < Base; end
class Base
  def self.inherited(k) = puts("late #{k}") if ARGV.size > 99
end
class After2 < Base; end
