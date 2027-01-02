#!/usr/bin/env ruby
# frozen_string_literal: true

require_relative "tu_owners"
require_relative "compiler_symbols"

# Roles are allowed directions. Legacy exceptions identify one exact import,
# including its provider. No filename or driver exclusions apply here.
module TuDependencies
  MATRIX = "tools/tu_roles.tsv"
  EXTRA = "tools/tu_dependencies.allow"
  FRONT = "tools/frontend_link.allow"
  HEADERS = "tools/frontend_include.allow"
  CLEAN = %w[base facts lower lir cprint].freeze
  CHECKER = "tools/tu_dependencies_check.rb"

  def self.matrix(text)
    lines = text.lines(chomp: true)
    raise "#{MATRIX}: invalid header" unless lines.shift == "importer\tpermitted_providers"
    rules = {}
    lines.each do |line|
      role, list, extra = line.split("\t", -1)
      providers = list.to_s.split
      raise "#{MATRIX}: invalid row #{line.inspect}" if extra || rules.key?(role) ||
        !providers.include?(role) || providers.uniq != providers || !(providers - TuOwners::ROLES).empty?
      rules[role] = providers
    end
    raise "#{MATRIX}: expected exactly one row per role" unless rules.keys.sort == TuOwners::ROLES.sort
    rules
  end

  def self.allowances(path, text)
    entries = Set.new
    text.each_line.with_index(1) do |line, n|
      line = line.sub(/#.*/, "").strip
      next if line.empty?
      fields = line.split(/\s+/, 3)
      if path == HEADERS
        raise "#{path}:#{n}: missing header or reason" unless fields.size == 3
        fields = fields.take(2) # the reason may change
      elsif fields.size != 3 || !fields[1].match?(/\A[A-Za-z_]\w*\z/) ||
            !fields.values_at(0, 2).all? { |s| s.match?(/\A[\w.-]+\.o\z/) }
        raise "#{path}:#{n}: malformed exception"
      end
      raise "#{path}:#{n}: duplicate #{line}" unless entries.add?(fields)
    end
    entries
  end

  # Compare against the PR merge commit's first parent without checking it
  # out or building it. Missing trees or policy files must not disable checks.
  def self.git(*args)
    out, err, st = Open3.capture3("git", *args)
    raise "git #{args.join(' ')}: #{err.strip}" unless st.success?
    out
  end

  def self.history(base, units, rules, lists)
    tree = git("rev-parse", "--verify", "--end-of-options", "#{base}^{tree}").strip
    present = git("ls-tree", "-r", "--name-only", tree, "--", "tools").lines(chomp: true)
    errors = []
    # Only the introducing PR has no preceding matrix and exception file.
    first = (present & [CHECKER, MATRIX, EXTRA]).empty?
    lists.each do |path, current|
      next if first && path == EXTRA
      previous = allowances(path, git("show", "#{tree}:#{path}"))
      (current - previous).each { |key| errors << "#{path}: new allowance #{key.join(' ')} over #{base}" }
    end
    unless first
      old = matrix(git("show", "#{tree}:#{MATRIX}"))
      rules.each do |role, providers|
        (providers - old.fetch(role)).each { |p| errors << "#{MATRIX}: new permission #{role} -> #{p}" }
      end
    end
    if !first || present.include?(TuOwners::PATH)
      previous = TuOwners.parse(git("show", "#{tree}:#{TuOwners::PATH}"))
      units.each do |src, unit|
        old_unit = previous[src]
        if old_unit && old_unit != unit
          errors << "#{src}: ownership changed from #{old_unit.to_a.join('/')} to #{unit.to_a.join('/')}"
        elsif !old_unit && %w[driver report].include?(unit.role)
          errors << "#{src}: new privileged #{unit.role} TU"
        end
      end
    end
    errors
  end

  def self.owners(units, paths, rbs)
    owners = {}
    units.each do |source, unit|
      next if unit.group == "trace" || (unit.group == "rbs" && !rbs)
      obj = source.delete_prefix("src/").sub(/\.c\z/, ".o")
      owners["build/csrc/#{obj}"] = unit.role
    end
    missing = owners.keys - paths
    extra = paths - owners.keys
    raise "missing compiler objects: #{missing.join(' ')}" unless missing.empty?
    raise "unowned compiler objects: #{extra.join(' ')}" unless extra.empty?
    owners.transform_keys { |p| File.basename(p) }
  end

  # Give a shortest symbol path for each clean consumer reaching legacy code,
  # including consumers whose direct provider is itself a permitted helper.
  def self.legacy_path(start, owners, graph)
    seen = Set[start]
    queue = [[start, start]]
    until queue.empty?
      obj, path = queue.shift
      graph.fetch(obj, {}).each do |provider, sym|
        next unless seen.add?(provider)
        witness = "#{path} --#{sym}--> #{provider}"
        return witness unless CLEAN.include?(owners.fetch(provider))
        queue << [provider, witness]
      end
    end
    nil
  end

  def self.check(owners, rules, allowed, references)
    errors = []
    graph = {}
    observed = Set.new
    references.each do |a, sym, b|
      next unless b # External to the compiler object set, e.g. libc.
      (graph[a] ||= {})[b] ||= sym
      importer, provider = owners.fetch(a), owners.fetch(b)
      next if rules.fetch(importer).include?(provider)
      key = [a, sym, b]
      observed << key
      next if allowed.include?(key) && !CLEAN.include?(importer)
      errors << "#{a} (#{importer}) --#{sym}--> #{b} (#{provider})"
    end
    (allowed - observed).each { |key| errors << "stale exception #{key.join(' ')}" }
    owners.each do |obj, role|
      next unless CLEAN.include?(role)
      path = legacy_path(obj, owners, graph)
      errors << "clean TU reaches legacy code: #{path}" if path
    end
    errors
  end

  def self.run(paths)
    units = TuOwners.read
    rules = matrix(File.binread(MATRIX))
    lists = [FRONT, EXTRA, HEADERS].to_h { |path| [path, allowances(path, File.binread(path))] }
    overlap = lists[FRONT] & lists[EXTRA]
    raise "duplicate exception in both lists: #{overlap.first.join(' ')}" unless overlap.empty?
    allowed = lists[FRONT] | lists[EXTRA]
    base = ENV["BOUNDARY_BASE"]
    raise "missing BOUNDARY_BASE for pull request" if ENV["GITHUB_EVENT_NAME"] == "pull_request" && base.to_s.empty?
    unless base.to_s.empty?
      # Report a changed owner or permission before the hundreds of
      # secondary violations that a single reclassification can cause.
      changes = history(base, units, rules, lists)
      raise changes.sort.join("\n") unless changes.empty?
    end
    roles = owners(units, paths, ENV["TU_RBS"] == "1")
    symbols = CompilerSymbols.read(paths, nm: ENV["NM"].to_s.empty? ? "nm" : ENV["NM"])
    errors = check(roles, rules, allowed, symbols.each_reference)
    raise errors.sort.join("\n") unless errors.empty?
    puts "tu-dependencies-check: pass (#{roles.size} objects, #{allowed.size} tracked dependencies)"
  end
end

if $PROGRAM_NAME == __FILE__
  begin
    TuDependencies.run(ARGV)
  rescue RuntimeError, SystemCallError, KeyError => e
    abort "tu-dependencies-check: FAIL #{e.message}"
  end
end
