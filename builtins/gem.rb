# RubyGems, as far as a compiled program can have it. CRuby starts with
# RubyGems loaded and library code asks it platform questions without a
# require (`Gem.win_platform?`, `Gem::Version.new(v) >= ...`). A compiled
# program has no gem machinery; these are the answers such code needs. The
# parser splices this file when the program names `Gem` and defines no Gem
# of its own.
module Gem
  VERSION = "4.0.20"
  class LoadError < ::LoadError
    attr_reader :name

    def initialize(msg = nil, name: nil)
      super(msg)
      @name = name
    end
  end
  class MissingSpecError < LoadError; end

  def self.win_platform? = false
  def self.java_platform? = false
  def self.ruby
    path = ::RbConfig.ruby
    /\s/.match?(path) ? "\"#{path}\"" : path
  end
  def self.ruby_version = Version.new(RUBY_VERSION)
  def self.platforms = []
  # no gem is activated in a compiled program, so no spec is loaded
  def self.loaded_specs = {}
  # no gem can provide a path: a compiled program has no gem to activate
  def self.try_activate(path) = false
  # a compiled program has no gem directory to search or to install into
  def self.path = []
  def self.default_dir = ""

  # Gem::Version: the runs of digits and of letters ("1.0.rc10" is
  # 1, 0, "rc", 10), numeric ones compared as numbers, a string segment (a
  # prerelease) sorting before any number -- RubyGems' own segmentation.
  class Version
    include Comparable
    attr_reader :segments

    def initialize(v)
      @version = v.to_s.strip
      @segments = @version.scan(/[0-9]+|[a-z]+/i).map { |s| s.match?(/\A\d+\z/) ? s.to_i : s }
    end

    def self.create(v) = new(v)
    def self.correct?(v) = v.to_s.strip.match?(/\A\d+(\.[0-9a-zA-Z]+)*\z/)

    def to_s = @version
    def version = @version
    def prerelease? = @segments.any? { |s| s.is_a?(String) }

    def <=>(other)
      o = other.is_a?(Version) ? other : Version.new(other.to_s)
      a = @segments
      b = o.segments
      n = a.size > b.size ? a.size : b.size
      i = 0
      while i < n
        x = i < a.size ? a[i] : 0
        y = i < b.size ? b[i] : 0
        if x.is_a?(Integer) && y.is_a?(Integer)
          return x < y ? -1 : 1 if x != y
        elsif x.is_a?(String) && y.is_a?(String)
          return x.to_s < y.to_s ? -1 : 1 if x != y
        else
          return x.is_a?(String) ? -1 : 1
        end
        i += 1
      end
      0
    end
  end

  # Gem::Specification: empty registry. A compiled program has no installed
  # gems, so queries return empty or raise Gem::MissingSpecError; the instance
  # accessors exist so callers inspecting specs (or Gem.loaded_specs values)
  # compile cleanly.
  class Specification
    # The empty registry's Enumerable surface: Enumerable's instance methods
    # as class methods over all, which is empty. (`extend Enumerable` would
    # compile each method a program adds to Enumerable with the class as self.)
    def self.map(*args, &blk) = all.map(*args, &blk)
    def self.collect(*args, &blk) = all.collect(*args, &blk)
    def self.flat_map(*args, &blk) = all.flat_map(*args, &blk)
    def self.collect_concat(*args, &blk) = all.collect_concat(*args, &blk)
    def self.select(*args, &blk) = all.select(*args, &blk)
    def self.filter(*args, &blk) = all.filter(*args, &blk)
    def self.filter_map(*args, &blk) = all.filter_map(*args, &blk)
    def self.reject(*args, &blk) = all.reject(*args, &blk)
    def self.find(*args, &blk) = all.find(*args, &blk)
    def self.detect(*args, &blk) = all.detect(*args, &blk)
    def self.find_all(*args, &blk) = all.find_all(*args, &blk)
    def self.find_index(*args, &blk) = all.find_index(*args, &blk)
    def self.each_with_index(*args, &blk) = all.each_with_index(*args, &blk)
    def self.each_with_object(*args, &blk) = all.each_with_object(*args, &blk)
    def self.group_by(*args, &blk) = all.group_by(*args, &blk)
    def self.partition(*args, &blk) = all.partition(*args, &blk)
    def self.sort_by(*args, &blk) = all.sort_by(*args, &blk)
    def self.min_by(*args, &blk) = all.min_by(*args, &blk)
    def self.max_by(*args, &blk) = all.max_by(*args, &blk)
    def self.sum(*args, &blk) = all.sum(*args, &blk)
    def self.count(*args, &blk) = all.count(*args, &blk)
    def self.first(*args, &blk) = all.first(*args, &blk)
    def self.include?(*args, &blk) = all.include?(*args, &blk)
    def self.member?(*args, &blk) = all.member?(*args, &blk)
    def self.any?(*args, &blk) = all.any?(*args, &blk)
    def self.all?(*args, &blk) = all.all?(*args, &blk)
    def self.none?(*args, &blk) = all.none?(*args, &blk)
    def self.one?(*args, &blk) = all.one?(*args, &blk)
    def self.reduce(*args, &blk) = all.reduce(*args, &blk)
    def self.inject(*args, &blk) = all.inject(*args, &blk)
    def self.take(*args, &blk) = all.take(*args, &blk)
    def self.take_while(*args, &blk) = all.take_while(*args, &blk)
    def self.drop(*args, &blk) = all.drop(*args, &blk)
    def self.drop_while(*args, &blk) = all.drop_while(*args, &blk)
    def self.zip(*args, &blk) = all.zip(*args, &blk)
    def self.tally(*args, &blk) = all.tally(*args, &blk)
    def self.uniq(*args, &blk) = all.uniq(*args, &blk)
    def self.to_set(*args, &blk) = all.to_set(*args, &blk)
    def self.entries(*args, &blk) = all.entries(*args, &blk)
    def self.min(*args, &blk) = all.min(*args, &blk)
    def self.max(*args, &blk) = all.max(*args, &blk)
    def self.sort(*args, &blk) = all.sort(*args, &blk)
    def self.to_a(*args, &blk) = all.to_a(*args, &blk)
    def self.to_h(*args, &blk) = all.to_h(*args, &blk)
    def self.lazy(*args, &blk) = all.lazy(*args, &blk)
    def self.grep(*args, &blk) = all.grep(*args, &blk)
    def self.grep_v(*args, &blk) = all.grep_v(*args, &blk)
    def self.minmax(*args, &blk) = all.minmax(*args, &blk)
    def self.minmax_by(*args, &blk) = all.minmax_by(*args, &blk)
    def self.cycle(*args, &blk) = all.cycle(*args, &blk)
    def self.chain(*enums) = enums.inject(all.chain) { |c, e| c.chain(e) }
    def self.chunk(*args, &blk) = all.chunk(*args, &blk)
    def self.chunk_while(&blk) = all.chunk_while(&blk)
    def self.compact(*args, &blk) = all.compact(*args, &blk)
    def self.each_cons(*args, &blk) = all.each_cons(*args, &blk)
    def self.each_entry(*args, &blk) = all.each_entry(*args, &blk)
    def self.each_slice(*args, &blk) = all.each_slice(*args, &blk)
    def self.reverse_each(*args, &blk) = all.reverse_each(*args, &blk)
    def self.slice_after(*args, &blk)
      if blk
        raise ArgumentError, "both pattern and block are given" unless args.empty?
        return all.slice_after(&blk)
      end
      raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 1)" unless args.size == 1
      all.slice_after(args[0])
    end
    def self.slice_before(*args, &blk)
      if blk
        raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 0)" unless args.empty?
        return all.slice_before(&blk)
      end
      raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 1)" unless args.size == 1
      all.slice_before(args[0])
    end
    def self.slice_when(&blk) = all.slice_when(&blk)

    attr_reader :name, :version, :gem_dir, :require_paths
    alias full_gem_path gem_dir

    def initialize(name = nil, version = nil)
      @name = name
      @version = version.nil? ? nil : (version.is_a?(Version) ? version : Version.new(version))
      @gem_dir = ""
      @require_paths = ["lib"]
      yield self if block_given?
    end

    def self.all = []
    def self.all_names = []
    def self.dirs = []
    def self.each(&blk)
      return [].each unless block_given?
      []
    end
    def self.latest_specs(prerelease = false) = []
    def self.latest_spec_for(name) = nil
    def self.stubs = []
    def self.stubs_for(name) = []
    def self.find_all_by_name(name, *requirements) = []
    def self.find_by_name(name, *requirements)
      raise MissingSpecError.new("Could not find '#{name}'", name: name)
    end
    def self.find_by_path(path) = nil
  end
end
