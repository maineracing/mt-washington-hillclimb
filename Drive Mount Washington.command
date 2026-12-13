#!/bin/zsh
set -eu
exec "${0:A:h}/Launch Vehicle Lab.command" -CarHillClimb "$@"
