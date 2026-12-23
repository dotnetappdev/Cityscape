#!/bin/sh
# Films the Cityscape trailer on this computer. Mac and Linux.
# Change --film-rate to 60 for a smoother film that is twice the size.
cd "$(dirname "$0")/.." && ./cityscape --trailer --film-rate 30
