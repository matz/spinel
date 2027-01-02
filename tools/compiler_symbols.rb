# frozen_string_literal: true

require "open3"
require "set"

# External C symbols of one compiler link, before any layer exclusions.
# The checkers identify objects by basename. Never merge two directories'
# copies of an object into a single set of imports.
class CompilerSymbols
  attr_reader :definitions, :imports

  # A source path in debug info or a string literal can contain the GCC
  # marker. Only pay for a section listing on a possible match.
  def self.lto?(path, bytes)
    return true if bytes.start_with?("BC\xc0\xde".b, "\xde\xc0\x17\x0b".b)
    return false unless bytes.include?(".gnu.lto_")

    tool = ENV.fetch("OBJDUMP", "objdump")
    out, err, status = Open3.capture3(tool, "-h", path, binmode: true)
    raise "#{tool} -h #{path} failed: #{err.strip}" unless status.success?
    out.match?(/^[ \t]*\d+[ \t]+\.gnu\.lto_/)
  end

  def self.read(paths, nm: "nm")
    raise "empty object manifest" if paths.empty?
    names = paths.map { |path| File.basename(path) }
    duplicate = names.tally.find { |_, n| n > 1 }
    raise "duplicate object basename #{duplicate.first}" if duplicate

    formats = paths.map do |path|
      bytes = File.binread(path)
      raise "#{path}: LTO object, rebuild without LTO" if lto?(path, bytes)
      # Mach-O and i386 COFF add an underscore to C names. Determine
      # the ABI even in a subset without a particular entry point.
      %w[feedface feedfacf cefaedfe cffaedfe].include?(bytes.unpack1("H8")) ||
        bytes.start_with?("\x4c\x01".b)
    end
    raise "mixed object ABIs" unless formats.uniq.size == 1

    out, err, status = Open3.capture3(nm, "-P", "-g", *paths, binmode: true)
    raise "#{nm} -P -g failed: #{err.strip}" unless status.success?
    warnings = err.lines.reject { |line| line.strip.end_with?(": no symbols") }
    raise "#{nm} -P -g: #{warnings.join.strip}" unless warnings.empty?
    new(names, out, formats.first)
  end

  def initialize(names, text, underscore)
    @definitions = {}
    @imports = Hash.new { |h, k| h[k] = Set.new }
    expected = names.to_set
    seen = Set.new
    current = names.first if names.one?
    text.each_line do |line|
      line = line.strip
      next if line.empty?
      # POSIX nm normally writes a heading per object, sometimes a
      # prefix on each line. Single-object output can omit the heading.
      if (m = /\A(.+\.o):(?:\s+(.*))?\z/.match(line))
        current = File.basename(m[1])
        raise "unexpected object in nm output: #{current}" unless expected.include?(current)
        seen << current
        line = m[2]
        next unless line
      end
      row = /\A(\S+)\s+([A-Za-z])(?:\s+(?:0x)?[0-9a-fA-F]+){0,2}\z/.match(line)
      raise "unexpected nm output: #{line}" unless current && row

      seen << current
      name, type = row.captures
      name = name.delete_prefix("_") if underscore
      case type
      when "U", "w", "v"
        @imports[current] << name
      when "T", "D", "B", "S", "C", "G", "R", "W", "V", "A"
        # MinGW reference stubs and i386 PIC thunks are linker-coalesced
        # helpers, not C providers owned by one translation unit.
        next if name.start_with?(".refptr.", "__x86.get_pc_thunk.")
        other = @definitions[name]
        raise "ambiguous symbol #{name}: #{other} and #{current}" if other && other != current
        @definitions[name] = current
      else
        raise "#{current}: unexpected nm type #{type} for #{name}"
      end
    end
    missing = expected - seen
    raise "no nm output for #{missing.to_a.join(' ')}" unless missing.empty?
    raise "nm returned no external symbols" if @definitions.empty? && @imports.empty?
  end

  # Preserve imports outside the manifest (provider nil) for the caller.
  def each_reference
    return enum_for(__method__) unless block_given?
    @imports.each do |obj, symbols|
      symbols.each { |symbol| yield obj, symbol, @definitions[symbol] }
    end
  end
end
