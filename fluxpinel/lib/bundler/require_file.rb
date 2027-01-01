# bundler/require_file -- .bundle/spinel.require, which `xpin bundle` writes
# beside the Gemfile. The first line has the version of the format and the
# name of the Gemfile. After it comes a line for each gem of the Gemfile: the
# name, the groups and the value of require:, with tabs between them. The
# value is true, false or file names, and a comma comes between two groups or
# two files.

module Bundler
  class BundlerError < StandardError; end
  class RequireFileError < BundlerError; end

  module RequireFile
    FORMAT = "# spinel.require 1"

    # The gems of the file beside gemfile, each as [name, groups, files].
    # files is nil for a gem that loads by its name.
    def self.read(gemfile)
      file = File.join(File.dirname(gemfile), ".bundle", "spinel.require")
      raise RequireFileError, "#{file} not found: run `xpin bundle`" unless File.file?(file)
      text = begin
        File.read(file, encoding: "UTF-8")
      rescue SystemCallError => e
        raise RequireFileError, "#{file} cannot be read: run `xpin bundle`: #{e.message}"
      end
      raise RequireFileError, "#{file} is not UTF-8: run `xpin bundle`" unless text.valid_encoding?
      format, *lines = text.lines(chomp: true)
      unless format&.start_with?("#{FORMAT} ")
        raise RequireFileError, "#{file} has a format that this Fluxpinel does not read: run `xpin bundle`"
      end
      made_from = format.delete_prefix("#{FORMAT} ")
      name = File.basename(gemfile)
      raise RequireFileError, "#{file} was made from #{made_from}, not from #{name}: run `xpin bundle`" unless made_from == name
      raise RequireFileError, "#{file} is older than #{gemfile}: run `xpin bundle`" if File.mtime(gemfile) > File.mtime(file)
      lines.map do |line|
        name, groups, required, rest = line.split("\t", -1)
        groups = groups.to_s.split(",", -1)
        if rest || [name, required, *groups].any? { |field| field.to_s.empty? } || groups.empty?
          raise RequireFileError, "#{file} has a line that is not of its format: run `xpin bundle`"
        end
        files = case required
                when "true" then nil
                when "false" then []
                else required.split(",", -1)
                end
        if files&.any?(&:empty?)
          raise RequireFileError, "#{file} has a line that is not of its format: run `xpin bundle`"
        end
        [name, groups, files]
      end
    end
  end
end
