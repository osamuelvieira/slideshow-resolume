#pragma once
#include <random>
#include <string>
#include <vector>
#include "FolderScanner.h"

// Helpers that decide the play order ("Ordem"). Pure functions, no OpenGL: unit tested.

// Position of `path` in `files`, or -1.
int FindFile( const std::vector< ImageFile >& files, const std::string& path );

// Random order for a new round. When possible, `notFirst` (the image that just played) does not
// open the round, so the same image is never shown twice in a row.
std::vector< ImageFile > NewRound( std::vector< ImageFile > files, const std::string& notFirst, std::mt19937& rng );

// Random order that starts with `first` (the image on screen) when it is in `files`: used when
// "Ordem" changes to Aleatoria in the middle of the show.
std::vector< ImageFile > ShuffledAfter( std::vector< ImageFile > files, const std::string& first, std::mt19937& rng );

// Applies a folder change to a random playlist without reshuffling it: files that are still
// there keep their order (with their new size/date), removed ones go away, and new ones are put
// at random places after `onAir`, so they show up still in this round.
std::vector< ImageFile > MergeShuffled( const std::vector< ImageFile >& playlist, const std::vector< ImageFile >& scanned,
                                        const std::string& onAir, std::mt19937& rng );
