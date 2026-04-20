//This file will contain the four methods that we will be working on 
//for p3
//CS 3214
//Spring 2025
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include <stdint.h>
#include <stddef.h> 
#include "mm.h"
#include "memlib.h"

#define totalBins 15 
#define alignedBlocks 16 //The doc mentions how alloctor needs to return return pointers that are aligned to 16-byte boundaries 
#define minBlockSize 32 //The min block that includes both the pointers, header, and aligned

//Defined team name
team_t team = {
    "TPCMBA",
    "Ahmed Joyia", "aj1640",
    "Kylor Chou", "kylorc0624",
};

//Going to define the list we are using, want to use something that is able 
//to handle multiple lists sizes as that will allow for better optimization
typedef struct segLists {
    size_t bitHeader; //encodes the sizes and allocation bit
    struct segLists *prevPos; //the previous position in the list
    struct segLists *nextPos; //the next poistion in the list
} segLists;

//Declearing the array of the segLists with the defined number, around like 15 bytes
//since in doc it says should return 16 byte allignment
static segLists *freeLists[totalBins];
static char *blockStart; //Pointer to the start block

//Helper function that simplifes the inline caluclation I was doing earlier

static inline size_t allocate(size_t start, size_t alloc)
{

}

//This method is performs all the proper initalizations like allocating the heap
//for both the malloc and calloc calls
int mm_init(void)
{
    //First we got to reset any of the current list heads to null
    for (int ii = 0; ii < totalBins; ii++)
    {
        freeLists[ii] = NULL;
    }

    //Need to initalize the heap space using the mem_sbrk()
    //so that after we can set up the blocks at the start and end of the heap
    blockStart = mem_sbrk(32);
    if (blockStart == NULL || blockStart == (void*) -1)
    {
        return -1;
    }

    //We do that by using fence blocks mentioned in the doc, so we allocate a tiny heap
    //region and mark the very start and very end as permenately allocated (removing edge cases)
    size_t *leftFence = (size_t *) ((char *)blockStart + 8);
    *leftFence = 0 | 0x1;  //allocating the pointers at the start then (we do +8) as that is the left of the fence

    //And for the right fence we do + 16 to match the requirment of "always return 16-byte aligned pointers"
    //which matches the allocator due to the blockstart being 32 bits
    size_t *rightFence = (size_t *) ((char *)blockStart + 16);
    *rightFence = 0 | 0x1;
    return 0;
}