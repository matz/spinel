# frozen_string_literal: true

# A role describes dependencies. A build group describes how Make compiles
# that source. In particular neither an object directory nor a filename
# beginning with "codegen" grants a role.
module TuOwners
  ROLES = %w[base model parse solve plan emit report driver facts lower lir cprint].freeze
  GROUPS = %w[core parser regexp rbs trace].freeze
  PATH = "tools/tu_owners.tsv"
  Unit = Struct.new(:role, :group)

  def self.parse(text)
    lines = text.lines(chomp: true)
    raise "#{PATH}: expected source, role and build columns" unless lines.shift == "source\trole\tbuild"

    units = {}
    lines.each_with_index do |line, i|
      source, role, group, extra = line.split("\t", -1)
      at = "#{PATH}:#{i + 2}"
      raise "#{at}: malformed row #{line.inspect}" if extra || !%r{\Asrc/(?:\w+/)*\w+\.c\z}.match?(source)
      raise "#{at}: unknown role #{role.inspect}" unless ROLES.include?(role)
      raise "#{at}: unknown build group #{group.inspect}" unless GROUPS.include?(group)
      raise "#{at}: duplicate owner for #{source}" if units.key?(source)
      units[source] = Unit.new(role, group)
    end
    raise "#{PATH}: empty inventory" if units.empty?
    units
  end

  def self.read
    units = parse(File.binread(PATH))
    files = Dir.glob("src/**/*.c", File::FNM_DOTMATCH)
    missing = files - units.keys
    stale = units.keys - files
    raise "unowned compiler source: #{missing.join(' ')}" unless missing.empty?
    raise "stale compiler source: #{stale.join(' ')}" unless stale.empty?
    units
  end

  def self.objects(units, group, dir = "build/csrc")
    units.filter_map do |source, unit|
      "#{dir}/#{source.delete_prefix('src/').delete_suffix('.c')}.o" if unit.group == group
    end
  end
end
