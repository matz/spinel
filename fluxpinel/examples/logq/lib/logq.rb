# logq -- an access log analyzer. This file is the native part of the
# project: Spinel compiles it. It is plain Ruby, and CRuby runs it too.
#
# The native part keeps the log in columns, one Array for each field, and
# does each loop over the rows: the parse, the filters, the sort and the
# counts. A query holds a selection: an Array of row numbers. It calls the
# methods below, and each method loops over the selection in native code.

module Logq
  class Table
    attr_reader :verbs, :paths, :statuses, :durations

    def initialize
      @verbs = []
      @paths = []
      @statuses = []
      @durations = []
    end

    def size = @statuses.size

    # a line: "2026-10-22T10:00:00 GET /api/users 200 0.123"
    def add(line)
      f = line.split(" ")
      @verbs << f[1]
      @paths << f[2]
      @statuses << f[3].to_i
      @durations << f[4].to_f
    end

    def row(i) = { "verb" => @verbs[i], "path" => @paths[i], "status" => @statuses[i], "duration" => @durations[i] }
  end

  TABLE = Table.new

  def self.load(path)
    File.foreach(path) { |line| TABLE.add(line) }
    TABLE.size
  end

  # The methods take a selection that a query passes back: a comment of
  # inline RBS types each parameter that no native code calls with a
  # value.

  # every row
  #: () -> Array[Integer]
  def self.all = (0...TABLE.size).to_a

  # the rows of sel whose field takes cond with ===: a value, a Range, a
  # Regexp or a class
  #: (Array[Integer], String, untyped) -> Array[Integer]
  def self.where(sel, field, cond)
    out = []
    case field
    when "verb" then sel.each { |i| out << i if cond === TABLE.verbs[i] }
    when "path" then sel.each { |i| out << i if cond === TABLE.paths[i] }
    when "status" then sel.each { |i| out << i if cond === TABLE.statuses[i] }
    when "duration" then sel.each { |i| out << i if cond === TABLE.durations[i] }
    else raise ArgumentError, "no field #{field}"
    end
    out
  end

  # the rows of sel whose duration is at least sec
  #: (Array[Integer], Float) -> Array[Integer]
  def self.slower(sel, sec) = sel.select { |i| TABLE.durations[i] >= sec }

  # the rows of sel for which the block of the query answers true: the
  # block runs in the interpreter, once for each row
  #: (Array[Integer]) { (Hash[String, untyped]) -> untyped } -> Array[Integer]
  def self.where_block(sel) = sel.select { |i| yield(TABLE.row(i)) }

  # the n rows of sel with the largest value of a numeric field; the row
  # number breaks a tie, so that each Ruby gives the same rows
  #: (Array[Integer], Integer, String) -> Array[Hash[String, untyped]]
  def self.top(sel, n, field)
    col = field == "status" ? TABLE.statuses.map(&:to_f) : TABLE.durations
    sel.sort_by { |i| [-col[i], i] }.first(n).map { |i| TABLE.row(i) }
  end

  # the number of rows of sel for each value of field
  #: (Array[Integer], String) -> Hash[String, Integer]
  def self.count_by(sel, field)
    counts = Hash.new(0)
    case field
    when "verb" then sel.each { |i| counts[TABLE.verbs[i]] += 1 }
    when "path" then sel.each { |i| counts[TABLE.paths[i]] += 1 }
    when "status" then sel.each { |i| counts[TABLE.statuses[i].to_s] += 1 }
    else raise ArgumentError, "no field #{field}"
    end
    counts.sort_by { |k, c| [-c, k] }.first(10).to_h
  end
end
