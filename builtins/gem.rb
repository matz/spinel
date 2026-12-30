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
  # the program's own files a glob names from the load path: a literal glob of
  # one `*` is answered when the program compiles (desugar_gem_find_files, the
  # plugins `Gem.find_files("x/*_plugin.rb").each { |f| require f }` loads).
  # Any other would search the installed gems as the program runs
  def self.find_files(glob, check_load_path = true)
    raise NotImplementedError, "Gem.find_files(#{glob.inspect}): the glob must be a literal with one *, in its last part"
    [""]
  end
  def self.find_latest_files(glob, check_load_path = true)
    raise NotImplementedError, "Gem.find_latest_files(#{glob.inspect}): the glob must be a literal with one *, in its last part"
    [""]
  end
  def self.default_dir = ""

  # Gem::Platform: the platform of the program, from RUBY_PLATFORM
  # ("x86_64-linux", "arm64-darwin23"), with no matching of other platforms.
  class Platform
    RUBY = "ruby"
    CURRENT = "current"
    attr_reader :cpu, :os, :version

    def self.local = new(RUBY_PLATFORM)

    def self.new(name)
      return RUBY if name.nil? || name == "" || name == RUBY
      super(name)
    end

    def initialize(name)
      name = RUBY_PLATFORM if name == CURRENT
      parts = name.to_s.split("-")
      # "x86_64-linux-musl": the libc belongs to the OS part
      if parts.length > 2 && !/\A\d+(\.\d+)?\z/.match?(parts[-1])
        extra = parts.pop
        parts[-1] = "#{parts[-1]}-#{extra}"
      end
      cpu = parts.shift
      @cpu = /i\d86/.match?(cpu.to_s) ? "x86" : cpu
      if parts.length == 2 && /\A\d+(\.\d+)?\z/.match?(parts[1])
        @os = parts[0]
        @version = parts[1]
      else
        os = parts[0]
        if os.nil?
          @cpu = nil
          os = cpu.to_s
        end
        split_os(os)
      end
    end

    # the name and the version of an OS part, by RubyGems' rule for each OS
    def split_os(os)
      @version = nil
      if (m = /aix(\d+)?/.match(os)) then @os = "aix"; @version = m[1]
      elsif os.include?("cygwin") then @os = "cygwin"
      elsif (m = /darwin(\d+)?/.match(os)) then @os = "darwin"; @version = m[1]
      elsif (m = /freebsd(\d+)?/.match(os)) then @os = "freebsd"; @version = m[1]
      elsif os == "java" || os == "jruby" then @os = "java"
      elsif (m = /\Ajava-?(\d+(?:\.\d+)*)?/.match(os)) then @os = "java"; @version = m[1]
      elsif (m = /linux-?(\w+)?/.match(os)) then @os = "linux"; @version = m[1]
      elsif os.include?("mingw32") then @os = "mingw32"
      elsif (m = /mingw-?(\w+)?/.match(os)) then @os = "mingw"; @version = m[1]
      elsif (m = /(mswin\d+)(_(\d+))?/.match(os))
        @os = m[1].to_s
        @version = m[3]
        @cpu = "x86" if @cpu.nil? && @os.end_with?("32")
      elsif os.include?("netbsdelf") then @os = "netbsdelf"
      elsif (m = /openbsd(\d+\.\d+)?/.match(os)) then @os = "openbsd"; @version = m[1]
      elsif (m = /solaris(\d+\.\d+)?/.match(os)) then @os = "solaris"; @version = m[1]
      elsif os.include?("wasi") then @os = "wasi"
      else @os = "unknown"
      end
    end
    private :split_os

    def to_a = [@cpu, @os, @version]
    def to_s = to_a.compact.join(@cpu.nil? ? "" : "-")
    def ==(other) = other.is_a?(Platform) && to_a == other.to_a
    alias eql? ==
    def hash = to_a.hash
  end

  # Gem::Version: the runs of digits and of letters ("1.0.rc10" is
  # 1, 0, "rc", 10), numeric ones compared as numbers, a string segment (a
  # prerelease) sorting before any number -- RubyGems' own segmentation.
  class Version
    include Comparable
    attr_reader :segments

    def initialize(v)
      s = v.to_s.strip
      @version = Version.correct?(s) ? s.gsub("-", ".pre.") : s.gsub(/-(?=[0-9A-Za-z])/, ".pre.")
      @segments = @version.scan(/[0-9]+|[a-z]+/i).map { |s| s.match?(/\A\d+\z/) ? s.to_i : s }
    end

    def self.create(v) = new(v)
    def self.correct?(v) = v.to_s.strip.match?(/\A[0-9]+(?:\.[0-9a-zA-Z]+)*(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?\z/)

    def to_s = @version
    def version = @version
    def prerelease? = @segments.any? { |s| s.is_a?(String) }
    def eql?(other) = other.is_a?(Version) && @version == other.version
    def hash = canonical_segments.hash

    def canonical_segments
      nums = []
      pres = []
      in_pre = false
      @segments.each do |s|
        in_pre = true if !in_pre && s.is_a?(String)
        if in_pre
          pres << s
        else
          nums << s
        end
      end
      nums.pop while !nums.empty? && nums.last == 0
      pres.pop while !pres.empty? && pres.last == 0
      out = nums + pres
      out.empty? ? [0] : out
    end

    def release
      return self unless prerelease?
      nums = []
      @segments.each do |s|
        break if s.is_a?(String)
        nums << s.to_s
      end
      Version.new(nums.join("."))
    end

    def bump
      segs = release.segments
      len = segs.size > 1 ? segs.size - 1 : 1
      parts = []
      i = 0
      while i < len
        v = segs[i].to_i
        v += 1 if i == len - 1
        parts << v.to_s
        i += 1
      end
      Version.new(parts.join("."))
    end

    def <=>(other)
      o = other.is_a?(Version) ? other : Version.new(other.to_s)
      a = canonical_segments
      b = o.canonical_segments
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

  # Gem::Requirement: version constraint matching (=, !=, >, <, >=, <=, ~>),
  # used by gems, Rails generators, and version checks.
  class Requirement
    class BadRequirementError < ArgumentError; end

    REQ_RE = /\A\s*(=|!=|>|<|>=|<=|~>)?\s*([0-9]+(?:\.[0-9a-zA-Z]+)*(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?)\s*\z/

    def self.default = new([">= 0"])

    def self.create(*inputs)
      return default if inputs.empty?
      if inputs.size == 1
        input = inputs[0]
        return input if input.is_a?(Requirement)
        return new(input) if input.is_a?(Array)
        return new([input]) if input.is_a?(String) || input.is_a?(Version)
        return new([input.to_str]) if input.respond_to?(:to_str)
        return default
      end
      new(inputs)
    end

    def self.parse(obj)
      return ["=", obj] if obj.is_a?(Version)
      m = obj.to_s.match(REQ_RE)
      raise BadRequirementError, "Illformed requirement [#{obj.inspect}]" unless m
      op = m[1]
      [op.nil? ? "=" : op, Version.new(m[2].to_s)]
    end

    def initialize(*requirements)
      @ops = []
      @versions = []
      items = []
      flatten_req(requirements, items)
      if items.empty?
        @ops << ">="
        @versions << Version.new("0")
        return
      end
      items.uniq.each do |item|
        if item.is_a?(Requirement)
          j = 0
          while j < item.__ops_size
            @ops << item.__op_at(j)
            @versions << item.__ver_at(j)
            j += 1
          end
        else
          pair = Requirement.parse(item)
          @ops << pair[0]
          @versions << pair[1]
        end
      end
    end

    # order-independent; a ~> version is taken as written
    def hash
      keys = []
      i = 0
      while i < @ops.size
        v = @versions[i]
        keys << (@ops[i] == "~>" ? [@ops[i], v.to_s].hash : [@ops[i], v.canonical_segments].hash)
        i += 1
      end
      keys.sort.hash
    end

    def requirements
      out = []
      i = 0
      while i < @ops.size
        out << [@ops[i], @versions[i]]
        i += 1
      end
      out
    end

    def as_list
      out = []
      i = 0
      while i < @ops.size
        out << "#{@ops[i]} #{@versions[i]}"
        i += 1
      end
      out
    end

    def to_s = as_list.join(", ")

    def none?
      @ops.size == 1 && @ops[0] == ">=" && @versions[0] == Version.new("0")
    end

    def prerelease? = @versions.any? { |v| v.prerelease? }

    def satisfied_by?(version)
      raise ArgumentError, "Need a Gem::Version: #{version.inspect}" unless version.is_a?(Version)
      i = 0
      while i < @ops.size
        op = @ops[i]
        rv = @versions[i]
        ok = if op == "="
          version == rv
        elsif op == "!="
          version != rv
        elsif op == ">"
          version > rv
        elsif op == "<"
          version < rv
        elsif op == ">="
          version >= rv
        elsif op == "<="
          version <= rv
        elsif op == "~>"
          version >= rv && version.release < rv.bump
        else
          false
        end
        return false unless ok
        i += 1
      end
      true
    end
    alias === satisfied_by?
    alias =~ satisfied_by?

    def ==(other)
      return nil unless other.is_a?(Requirement)
      n = @ops.size
      return false unless other.__ops_size == n
      used = Array.new(n, false)
      i = 0
      while i < n
        op = @ops[i]
        ver = @versions[i]
        found = false
        j = 0
        while j < n
          if !used[j] && other.__op_at(j) == op
            ov = other.__ver_at(j)
            if op == "~>" ? ver.eql?(ov) : ver == ov
              used[j] = true
              found = true
              break
            end
          end
          j += 1
        end
        return false unless found
        i += 1
      end
      true
    end

    def __ops_size = @ops.size
    def __op_at(i) = @ops[i]
    def __ver_at(i) = @versions[i]

    private

    def flatten_req(v, out)
      if v.is_a?(Array)
        v.each { |x| flatten_req(x, out) }
      elsif !v.nil?
        out << v
      end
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

    attr_accessor :name
    attr_reader :version, :gem_dir, :require_paths
    alias full_gem_path gem_dir

    def version=(version)
      @version = version.nil? ? nil : (version.is_a?(Version) ? version : Version.new(version))
    end

    def full_name = "#{@name}-#{@version}"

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
